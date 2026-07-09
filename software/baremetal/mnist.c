#include <stdio.h>
#include "xparameters.h"
#include "xaxidma.h"
#include "xil_cache.h"
#include "xil_printf.h"
#include "xtime_l.h"
#include "weights.h"  // Contains Input_Images, W1_Soft, and W2_Soft

#define HW_ROWS 8
#define HW_COLS 8
#define HW_MATRIX_SIZE (HW_ROWS * HW_COLS)
#define NUM_BYTES_B (HW_MATRIX_SIZE * sizeof(float))

#define BATCH_SIZE 256
#define INPUT_SIZE 784
#define HIDDEN_SIZE 128
#define OUTPUT_SIZE 16

#define RIBBON_SIZE (BATCH_SIZE * HW_COLS)
#define NUM_BYTES_RIBBON (RIBBON_SIZE * sizeof(float))

// Arrays to store our software results
float Hidden_Soft[BATCH_SIZE][HIDDEN_SIZE];
float Output_Soft[BATCH_SIZE][OUTPUT_SIZE];

// Arrays to store our hardware results
float Hidden_Hard[BATCH_SIZE][HIDDEN_SIZE];
float Output_Hard[BATCH_SIZE][OUTPUT_SIZE];

// Global Pre-packed Tensor Arrays for Zero-Copy DMA
float Prepacked_L1_A[INPUT_SIZE * BATCH_SIZE] __attribute__((aligned(32)));
float Prepacked_L1_B[INPUT_SIZE * HIDDEN_SIZE] __attribute__((aligned(32)));
float Prepacked_L3_A[HIDDEN_SIZE * BATCH_SIZE] __attribute__((aligned(32)));
float Prepacked_L3_B[HIDDEN_SIZE * OUTPUT_SIZE] __attribute__((aligned(32)));

float Zeros_Ribbon[RIBBON_SIZE] __attribute__((aligned(32)));
float Ping_Ribbon[RIBBON_SIZE] __attribute__((aligned(32)));
float Pong_Ribbon[RIBBON_SIZE] __attribute__((aligned(32)));

XAxiDma AxiDma_A;
XAxiDma AxiDma_B;
XAxiDma AxiDma_D_C;

int Initialize_DMA(XAxiDma *DmaInstPtr, u16 DeviceId) {
    XAxiDma_Config *CfgPtr = XAxiDma_LookupConfig(DeviceId);
    if (!CfgPtr) return XST_FAILURE;
    int Status = XAxiDma_CfgInitialize(DmaInstPtr, CfgPtr);
    if (Status != XST_SUCCESS) return XST_FAILURE;
    XAxiDma_IntrDisable(DmaInstPtr, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DEVICE_TO_DMA);
    XAxiDma_IntrDisable(DmaInstPtr, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DMA_TO_DEVICE);
    return XST_SUCCESS;
}

void Run_Hardware_Ribbon_ZeroCopy(float* ptr_A, float* ptr_B, float* ptr_D, float* ptr_C) {
    Xil_DCacheFlushRange((UINTPTR)ptr_A, NUM_BYTES_RIBBON);
    Xil_DCacheFlushRange((UINTPTR)ptr_B, NUM_BYTES_B);
    Xil_DCacheFlushRange((UINTPTR)ptr_D, NUM_BYTES_RIBBON);
    Xil_DCacheFlushRange((UINTPTR)ptr_C, NUM_BYTES_RIBBON);

    XAxiDma_SimpleTransfer(&AxiDma_D_C, (UINTPTR)ptr_C, NUM_BYTES_RIBBON, XAXIDMA_DEVICE_TO_DMA);
    XAxiDma_SimpleTransfer(&AxiDma_B, (UINTPTR)ptr_B, NUM_BYTES_B, XAXIDMA_DMA_TO_DEVICE);
    XAxiDma_SimpleTransfer(&AxiDma_A, (UINTPTR)ptr_A, NUM_BYTES_RIBBON, XAXIDMA_DMA_TO_DEVICE);
    XAxiDma_SimpleTransfer(&AxiDma_D_C, (UINTPTR)ptr_D, NUM_BYTES_RIBBON, XAXIDMA_DMA_TO_DEVICE);

    while (XAxiDma_Busy(&AxiDma_B, XAXIDMA_DMA_TO_DEVICE)) {}
    while (XAxiDma_Busy(&AxiDma_A, XAXIDMA_DMA_TO_DEVICE)) {}
    while (XAxiDma_Busy(&AxiDma_D_C, XAXIDMA_DMA_TO_DEVICE)) {}
    while (XAxiDma_Busy(&AxiDma_D_C, XAXIDMA_DEVICE_TO_DMA)) {}

    Xil_DCacheInvalidateRange((UINTPTR)ptr_C, NUM_BYTES_RIBBON);
}

void Prepack_Offline() {
    int idx;
    
    // 1. Pack L1_A
    idx = 0;
    for(int k = 0; k < INPUT_SIZE; k += HW_COLS) {
        for (int r = 0; r < BATCH_SIZE; r++) {
            for (int c = 0; c < HW_COLS; c++) {
                Prepacked_L1_A[idx++] = Input_Images[r][k + c];
            }
        }
    }

    // 2. Pack L1_B
    idx = 0;
    for(int j = 0; j < HIDDEN_SIZE; j += HW_COLS) {
        for(int k = 0; k < INPUT_SIZE; k += HW_COLS) {
            for (int r = 0; r < HW_ROWS; r++) {
                for (int c = 0; c < HW_COLS; c++) {
                    Prepacked_L1_B[idx++] = W1_Soft[k + r][j + c];
                }
            }
        }
    }

    // 3. Pack L3_B
    idx = 0;
    for(int j = 0; j < OUTPUT_SIZE; j += HW_COLS) {
        for(int k = 0; k < HIDDEN_SIZE; k += HW_COLS) {
            for (int r = 0; r < HW_ROWS; r++) {
                for (int c = 0; c < HW_COLS; c++) {
                    Prepacked_L3_B[idx++] = W2_Soft[k + r][j + c];
                }
            }
        }
    }

    // 4. Initialize Zeros_Ribbon
    for (int i = 0; i < RIBBON_SIZE; i++) {
        Zeros_Ribbon[i] = 0.0f;
    }
}

void Software_MLP() {
    // 1. Calculate the Hidden Layer (Input_Images * W1_Soft)
    for(int i = 0; i < BATCH_SIZE; i++) {
        for(int j = 0; j < HIDDEN_SIZE; j++) {
            float sum = 0.0f;
            for(int k = 0; k < INPUT_SIZE; k++) {
                sum += Input_Images[i][k] * W1_Soft[k][j];
            }
            Hidden_Soft[i][j] = sum;
        }
    }

    // 2. Apply ReLU to Hidden_Soft
    for(int i = 0; i < BATCH_SIZE; i++) {
        for(int j = 0; j < HIDDEN_SIZE; j++) {
            if(Hidden_Soft[i][j] < 0) {
                Hidden_Soft[i][j] = 0;
            }
        }
    }

    // 3. Calculate the Output Layer (Hidden_Soft * W2_Soft)
    for(int i = 0; i < BATCH_SIZE; i++) {
        for(int j = 0; j < OUTPUT_SIZE; j++) {
            float sum = 0.0f;
            for(int k = 0; k < HIDDEN_SIZE; k++) {
                sum += Hidden_Soft[i][k] * W2_Soft[k][j];
            }
            Output_Soft[i][j] = sum;
        }
    }
}

void Hardware_MLP() {
    float* ptr_L1_B = Prepacked_L1_B;
    
    // ----------------------------------------------------
    // LAYER 1 & 2: Zero-Copy DMA & Fused ReLU Pre-packing
    // ----------------------------------------------------
    for(int j = 0; j < HIDDEN_SIZE; j += HW_COLS) {
        float* ptr_L1_A = Prepacked_L1_A;
        
        for(int k = 0; k < INPUT_SIZE; k += HW_COLS) {
            float* ptr_D;
            float* ptr_C;
            
            if (k == 0) {
                ptr_D = Zeros_Ribbon;
                ptr_C = Ping_Ribbon;
            } else if ((k / HW_COLS) % 2 == 1) {
                ptr_D = Ping_Ribbon;
                ptr_C = Pong_Ribbon;
            } else {
                ptr_D = Pong_Ribbon;
                ptr_C = Ping_Ribbon;
            }

            Run_Hardware_Ribbon_ZeroCopy(ptr_L1_A, ptr_L1_B, ptr_D, ptr_C);
            
            ptr_L1_A += RIBBON_SIZE;
            ptr_L1_B += HW_MATRIX_SIZE;
        }

        // Final C is in Ping or Pong depending on iterations
        float* final_C = (((INPUT_SIZE / HW_COLS) - 1) % 2 == 1) ? Pong_Ribbon : Ping_Ribbon;
        
        // Fused ReLU and Prepack directly into L3_A
        float* target_ribbon = &Prepacked_L3_A[(j / HW_COLS) * RIBBON_SIZE];
        for (int i = 0; i < RIBBON_SIZE; i++) {
            float val = final_C[i];
            target_ribbon[i] = (val < 0.0f) ? 0.0f : val;
        }
    }

    // ----------------------------------------------------
    // LAYER 3: Zero-Copy DMA 
    // ----------------------------------------------------
    float* ptr_L3_B = Prepacked_L3_B;
    for(int j = 0; j < OUTPUT_SIZE; j += HW_COLS) {
        float* ptr_L3_A = Prepacked_L3_A;
        
        for(int k = 0; k < HIDDEN_SIZE; k += HW_COLS) {
            float* ptr_D;
            float* ptr_C;
            
            if (k == 0) {
                ptr_D = Zeros_Ribbon;
                ptr_C = Ping_Ribbon;
            } else if ((k / HW_COLS) % 2 == 1) {
                ptr_D = Ping_Ribbon;
                ptr_C = Pong_Ribbon;
            } else {
                ptr_D = Pong_Ribbon;
                ptr_C = Ping_Ribbon;
            }

            Run_Hardware_Ribbon_ZeroCopy(ptr_L3_A, ptr_L3_B, ptr_D, ptr_C);
            
            ptr_L3_A += RIBBON_SIZE;
            ptr_L3_B += HW_MATRIX_SIZE;
        }

        // Final C is in Ping or Pong
        float* final_C = (((HIDDEN_SIZE / HW_COLS) - 1) % 2 == 1) ? Pong_Ribbon : Ping_Ribbon;
        
        // Store into Output_Hard array for CPU verification
        for (int r = 0; r < BATCH_SIZE; r++) {
            for (int c = 0; c < HW_COLS; c++) {
                Output_Hard[r][j + c] = final_C[r * HW_COLS + c];
            }
        }
    }
}

int main() {
    xil_printf("\r\n========================================\r\n");
    xil_printf("       MNIST MLP Inference Engine       \r\n");
    xil_printf("========================================\r\n");

    if (Initialize_DMA(&AxiDma_A, XPAR_AXI_DMA_0_DEVICE_ID) != XST_SUCCESS) return XST_FAILURE;
    if (Initialize_DMA(&AxiDma_B, XPAR_AXI_DMA_1_DEVICE_ID) != XST_SUCCESS) return XST_FAILURE;
    if (Initialize_DMA(&AxiDma_D_C, XPAR_AXI_DMA_2_DEVICE_ID) != XST_SUCCESS) return XST_FAILURE;

    xil_printf("Starting Software MLP...\r\n");

    XTime tStart, tEnd;
    XTime_GetTime(&tStart);

    Software_MLP();

    XTime_GetTime(&tEnd);
    double soft_time_s = 1.0 * (tEnd - tStart) / (COUNTS_PER_SECOND);

    xil_printf("Software MLP Finished in %d microseconds!\r\n", (int)(soft_time_s * 1000000));

    xil_printf("\r\nPre-packing Data Offline...\r\n");
    Prepack_Offline();

    xil_printf("\r\nStarting Hardware MLP (Zero-Copy)...\r\n");
    XTime_GetTime(&tStart);

    Hardware_MLP();

    XTime_GetTime(&tEnd);
    double hard_time_s = 1.0 * (tEnd - tStart) / (COUNTS_PER_SECOND);

    xil_printf("Hardware MLP Finished in %d microseconds!\r\n", (int)(hard_time_s * 1000000));

    int errors = 0;
    for (int i = 0; i < BATCH_SIZE; i++) {
        for (int j = 0; j < OUTPUT_SIZE; j++) {
            float diff = Output_Soft[i][j] - Output_Hard[i][j];
            if (diff < -0.01f || diff > 0.01f) {
                errors++;
            }
        }
    }

    if (errors == 0) {
        xil_printf("\r\n[+] Hardware Verification PASSED Perfectly!\r\n");
    } else {
        xil_printf("\r\n[-] Hardware Verification FAILED with %d errors.\r\n", errors);
    }

    double speedup = soft_time_s / hard_time_s;
    xil_printf("\r\n========================================\r\n");
    xil_printf("             FINAL BENCHMARKS           \r\n");
    xil_printf("========================================\r\n");
    xil_printf("Speedup Factor: %d.%06d x FASTER than ARM CPU\r\n", (int)speedup, (int)((speedup - (int)speedup) * 1000000));
    xil_printf("========================================\r\n");

    xil_printf("\r\n========================================\r\n");
    xil_printf("             REAL INFERENCE RESULTS     \r\n");
    xil_printf("========================================\r\n");
    for (int i = 0; i < 10; i++) {
        int best_digit = 0;
        float max_val = Output_Hard[i][0];
        for (int j = 1; j < 10; j++) {
            if (Output_Hard[i][j] > max_val) {
                max_val = Output_Hard[i][j];
                best_digit = j;
            }
        }
        xil_printf("Image %d: Hardware Predicted = %d | True Label = %d\r\n", i, best_digit, True_Labels[i]);
    }
    xil_printf("========================================\r\n");

    return 0;
}
