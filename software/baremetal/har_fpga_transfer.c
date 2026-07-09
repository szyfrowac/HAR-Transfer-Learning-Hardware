#include <stdio.h>
#include <math.h>
#include "xparameters.h"
#include "xaxidma.h"
#include "xil_cache.h"
#include "har_weights_GPT.h"
#include "xtmrctr.h"

// CNN Dimensions & Hyperparameters
#define TIME_STEPS_IN 128
#define CONV1_CH 32
#define POOL1_STEPS 64
#define CONV2_CH 64
#define POOL2_STEPS 32
#define FLATTEN_SIZE 2048
#define REDUCE_SIZE 128
#define NUM_CLASSES_REAL 6

#define LEARNING_RATE 0.01f
#define EPOCHS 10

// Hardware Dimensions
#define HW_ROWS 8
#define HW_COLS 8
#define HW_MATRIX_SIZE 64

// CPU Buffers (Frozen CNN Extractor)
float conv1_out[CONV1_CH][TIME_STEPS_IN];
float pool1_out[CONV1_CH][POOL1_STEPS];
float conv2_out[CONV2_CH][POOL1_STEPS];
float pool2_out[CONV2_CH][POOL2_STEPS];
float flatten_out[FLATTEN_SIZE];
float reduce_out[REDUCE_SIZE];

// Forward Pass (M=1, K=128, N=8) -> 16 chunks of 8x8
float Ping_Ribbon_Fwd[8] __attribute__((aligned(32)));
float Pong_Ribbon_Fwd[8] __attribute__((aligned(32)));
float Zeros_Ribbon_Fwd[8] __attribute__((aligned(32)));
float Bias_Ribbon_Fwd[8] __attribute__((aligned(32)));

float HW_A_Fwd[8] __attribute__((aligned(32)));
float HW_B_Fwd[64] __attribute__((aligned(32)));

float A_Back[128 * 8] __attribute__((aligned(32)));
float B_Back[8 * 8] __attribute__((aligned(32)));
float Zeros_Ribbon_Back[128 * 8] __attribute__((aligned(32)));
float dWeights_Hard[128 * 8] __attribute__((aligned(32)));

XAxiDma AxiDma_A;
XAxiDma AxiDma_B;
XAxiDma AxiDma_D_C;

// Helper Functions
float relu(float x) { return (x > 0.0f) ? x : 0.0f; }

int Initialize_DMA(XAxiDma *DmaInstPtr, u16 DeviceId) {
    XAxiDma_Config *CfgPtr = XAxiDma_LookupConfig(DeviceId);
    if (!CfgPtr) return XST_FAILURE;
    int Status = XAxiDma_CfgInitialize(DmaInstPtr, CfgPtr);
    if (Status != XST_SUCCESS) return XST_FAILURE;
    XAxiDma_IntrDisable(DmaInstPtr, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DEVICE_TO_DMA);
    XAxiDma_IntrDisable(DmaInstPtr, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DMA_TO_DEVICE);
    return XST_SUCCESS;
}

void Run_Hardware_Ribbon(float* ptr_A, float* ptr_B, float* ptr_D, float* ptr_C, int ribbon_len) {
    int num_bytes_ribbon = ribbon_len * sizeof(float);
    int num_bytes_b = HW_MATRIX_SIZE * sizeof(float); // B is always 8x8 (64 floats)

    Xil_DCacheFlushRange((UINTPTR)ptr_A, num_bytes_ribbon);
    Xil_DCacheFlushRange((UINTPTR)ptr_B, num_bytes_b);
    Xil_DCacheFlushRange((UINTPTR)ptr_D, num_bytes_ribbon);
    Xil_DCacheFlushRange((UINTPTR)ptr_C, num_bytes_ribbon);

    XAxiDma_SimpleTransfer(&AxiDma_D_C, (UINTPTR)ptr_C, num_bytes_ribbon, XAXIDMA_DEVICE_TO_DMA);
    XAxiDma_SimpleTransfer(&AxiDma_B, (UINTPTR)ptr_B, num_bytes_b, XAXIDMA_DMA_TO_DEVICE);
    XAxiDma_SimpleTransfer(&AxiDma_A, (UINTPTR)ptr_A, num_bytes_ribbon, XAXIDMA_DMA_TO_DEVICE);
    XAxiDma_SimpleTransfer(&AxiDma_D_C, (UINTPTR)ptr_D, num_bytes_ribbon, XAXIDMA_DMA_TO_DEVICE);

    while (XAxiDma_Busy(&AxiDma_B, XAXIDMA_DMA_TO_DEVICE)) {}
    while (XAxiDma_Busy(&AxiDma_A, XAXIDMA_DMA_TO_DEVICE)) {}
    while (XAxiDma_Busy(&AxiDma_D_C, XAXIDMA_DMA_TO_DEVICE)) {}
    while (XAxiDma_Busy(&AxiDma_D_C, XAXIDMA_DEVICE_TO_DMA)) {}

    Xil_DCacheInvalidateRange((UINTPTR)ptr_C, num_bytes_ribbon);
}

// 1. CPU Feature Extractor (Frozen CNN)
void cpu_extract_features(int sample_idx) {
    const float* input_sample = &Test_Input_Data[sample_idx * CONV1_IN * TIME_STEPS_IN];

    // CONV1D
    for (int oc = 0; oc < CONV1_CH; oc++) {
        for (int t = 0; t < TIME_STEPS_IN; t++) {
            float sum = B_Conv1[oc];
            for (int ic = 0; ic < CONV1_IN; ic++) {
                for (int k = 0; k < 3; k++) {
                    int t_in = t + k - 1;
                    float val = (t_in >= 0 && t_in < TIME_STEPS_IN) ? input_sample[ic * TIME_STEPS_IN + t_in] : 0.0f;
                    sum += val * W_Conv1[(oc * CONV1_IN * 3) + (ic * 3) + k];
                }
            }
            conv1_out[oc][t] = relu(sum);
        }
    }

    // POOL1D
    for (int oc = 0; oc < CONV1_CH; oc++) {
        for (int t = 0; t < POOL1_STEPS; t++) {
            float v1 = conv1_out[oc][t * 2];
            float v2 = conv1_out[oc][t * 2 + 1];
            pool1_out[oc][t] = (v1 > v2) ? v1 : v2;
        }
    }

    // CONV2D
    for (int oc = 0; oc < CONV2_CH; oc++) {
        for (int t = 0; t < POOL1_STEPS; t++) {
            float sum = B_Conv2[oc];
            for (int ic = 0; ic < CONV1_CH; ic++) {
                for (int k = 0; k < 3; k++) {
                    int t_in = t + k - 1;
                    float val = (t_in >= 0 && t_in < POOL1_STEPS) ? pool1_out[ic][t_in] : 0.0f;
                    sum += val * W_Conv2[(oc * CONV1_CH * 3) + (ic * 3) + k];
                }
            }
            conv2_out[oc][t] = relu(sum);
        }
    }

    // POOL2D
    for (int oc = 0; oc < CONV2_CH; oc++) {
        for (int t = 0; t < POOL2_STEPS; t++) {
            float v1 = conv2_out[oc][t * 2];
            float v2 = conv2_out[oc][t * 2 + 1];
            pool2_out[oc][t] = (v1 > v2) ? v1 : v2;
        }
    }

    // FLATTEN
    for (int oc = 0; oc < CONV2_CH; oc++) {
        for (int t = 0; t < POOL2_STEPS; t++) {
            flatten_out[oc * POOL2_STEPS + t] = pool2_out[oc][t];
        }
    }

    // FC_REDUCE (To exactly 128 dimensions)
    for (int i = 0; i < REDUCE_SIZE; i++) {
        float sum = B_Reduce[i];
        for (int j = 0; j < FLATTEN_SIZE; j++) {
            sum += flatten_out[j] * W_Reduce[i * FLATTEN_SIZE + j];
        }
        reduce_out[i] = relu(sum);
    }
}


// 2. FPGA Transfer Learning Logic
int main() {
    printf("\n============================================\n");
    printf("   FPGA Edge Transfer Learning    \n");
    printf("============================================\n");

    printf("[DEBUG] Initializing DMA...\n");

    // Initialize DMA
    if (Initialize_DMA(&AxiDma_A, XPAR_AXI_DMA_0_DEVICE_ID) != XST_SUCCESS) {
        printf("[ERROR] Failed to initialize DMA A!\n");
        return XST_FAILURE;
    }
    if (Initialize_DMA(&AxiDma_B, XPAR_AXI_DMA_1_DEVICE_ID) != XST_SUCCESS) {
        printf("[ERROR] Failed to initialize DMA B!\n");
        return XST_FAILURE;
    }
    if (Initialize_DMA(&AxiDma_D_C, XPAR_AXI_DMA_2_DEVICE_ID) != XST_SUCCESS) {
        printf("[ERROR] Failed to initialize DMA D_C!\n");
        return XST_FAILURE;
    }

    printf("[DEBUG] DMAs Initialized Successfully.\n");

    XTmrCtr TimerCounterInst;
    XTmrCtr_Initialize(&TimerCounterInst, XPAR_TMRCTR_0_DEVICE_ID);
    XTmrCtr_SetOptions(&TimerCounterInst, 0, XTC_AUTO_RELOAD_OPTION);
    XTmrCtr_Start(&TimerCounterInst, 0);

    for(int i=0; i<8; i++) Zeros_Ribbon_Fwd[i] = 0.0f;
    for(int i=0; i<(128*8); i++) Zeros_Ribbon_Back[i] = 0.0f;

    for (int epoch = 0; epoch < EPOCHS; epoch++) {

        printf("\n[DEBUG] Starting Epoch %d...\n", epoch + 1);
        int correct_predictions = 0;
        float total_loss = 0.0f;

        for (int sample = 0; sample < TEST_SAMPLES; sample++) {

            // 1. Feature Extractor (CPU)
            cpu_extract_features(sample);

            for(int i=0; i<8; i++) Bias_Ribbon_Fwd[i] = B_Head_Init[i];

            // 2. FORWARD PASS (FPGA)
            float* ptr_A = reduce_out;
            float* ptr_B = W_Head_Init;

            for (int k = 0; k < REDUCE_SIZE; k += 8) {

                for(int i=0; i<8; i++) HW_A_Fwd[i] = ptr_A[i];
                for(int r=0; r<8; r++) { for(int c=0; c<8; c++) { HW_B_Fwd[c*8+r] = ptr_B[r*8+c]; } }

                float* ptr_D;
                float* ptr_C;
                if (k == 0) {
                    ptr_D = Bias_Ribbon_Fwd;
                    ptr_C = Ping_Ribbon_Fwd;
                } else if ((k / 8) % 2 == 1) {
                    ptr_D = Ping_Ribbon_Fwd;
                    ptr_C = Pong_Ribbon_Fwd;
                } else {
                    ptr_D = Pong_Ribbon_Fwd;
                    ptr_C = Ping_Ribbon_Fwd;
                }

                Run_Hardware_Ribbon(HW_A_Fwd, HW_B_Fwd, ptr_D, ptr_C, 8);

                ptr_A += 8;
                ptr_B += 64; // 8x8 chunk
            }

            float* scores = (((REDUCE_SIZE / 8) - 1) % 2 == 1) ? Pong_Ribbon_Fwd : Ping_Ribbon_Fwd;

            // 3. LOSS & GRADIENTS (CPU)
            // Softmax
            float max_score = scores[0];
            int pred_class = 0;
            for (int i = 1; i < NUM_CLASSES_REAL; i++) {
                if (scores[i] > max_score) {
                    max_score = scores[i];
                    pred_class = i;
                }
            }
            if (pred_class == Test_Labels[sample]) correct_predictions++;

            float sum_exp = 0.0f;
            float probs[8] = {0};
            for (int i = 0; i < NUM_CLASSES_REAL; i++) {
                probs[i] = expf(scores[i] - max_score);
                sum_exp += probs[i];
            }
            for (int i = 0; i < NUM_CLASSES_REAL; i++) {
                probs[i] /= sum_exp;
            }

            // Cross-Entropy Loss
            int target = Test_Labels[sample];
            total_loss += -logf(probs[target] + 1e-7f);

            // dScores = probs - OneHot(target)
            float dScores[8] = {0};
            for (int i = 0; i < NUM_CLASSES_REAL; i++) {
                dScores[i] = probs[i];
                if (i == target) dScores[i] -= 1.0f;
            }

            // 4. BACKWARD PASS (FPGA)
            for(int i=0; i<128*8; i++) A_Back[i] = 0.0f;
            for(int i=0; i<8*8; i++) B_Back[i] = 0.0f;

            for(int i = 0; i < 128; i++) A_Back[i * 8 + 0] = reduce_out[i];
            for(int j = 0; j < 8; j++) B_Back[j * 8 + 0] = dScores[j];

            u32 t_start = XTmrCtr_GetValue(&TimerCounterInst, 0);
            Run_Hardware_Ribbon(A_Back, B_Back, Zeros_Ribbon_Back, dWeights_Hard, 128 * 8);
            u32 t_end = XTmrCtr_GetValue(&TimerCounterInst, 0);

            if (epoch == 1 && sample == 0) {
                printf("\n[PROFILING] 128x8 Backward Pass math took %u hardware clock cycles\n", (unsigned int)(t_end - t_start));
            }

            // 5. WEIGHT UPDATE (CPU)
            for (int i = 0; i < 128 * 8; i++) {
                W_Head_Init[i] -= LEARNING_RATE * dWeights_Hard[i];
            }
            for (int i = 0; i < NUM_CLASSES_REAL; i++) {
                B_Head_Init[i] -= LEARNING_RATE * dScores[i];
            }

            if (sample % 50 == 0) printf("\r  .. Processed %d / %d samples ..", sample, TEST_SAMPLES);
        }

        float accuracy = ((float)correct_predictions / TEST_SAMPLES) * 100.0f;
        printf("\rEpoch %02d | Loss: %.4f | Accuracy: %.2f%%    \n", epoch + 1, total_loss / TEST_SAMPLES, accuracy);
    }

    printf("\nTransfer Learning Complete! Model successfully personalized!\n");
    return 0;
}
