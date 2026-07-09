#include <stdio.h>
#include <math.h>
#include "har_weights_GPT.h"

// Define sizes based on our PyTorch architecture
#define TIME_STEPS_IN 128
#define CONV1_CH 32
#define POOL1_STEPS (TIME_STEPS_IN / 2) // 64

#define CONV2_CH 64
#define POOL2_STEPS (POOL1_STEPS / 2)   // 32

#define FLATTEN_SIZE (CONV2_CH * POOL2_STEPS) // 2048
#define REDUCE_SIZE 128
#define NUM_CLASSES_REAL 6

// Memory buffers for intermediate layer outputs
float conv1_out[CONV1_CH][TIME_STEPS_IN];
float pool1_out[CONV1_CH][POOL1_STEPS];
float conv2_out[CONV2_CH][POOL1_STEPS];
float pool2_out[CONV2_CH][POOL2_STEPS];
float flatten_out[FLATTEN_SIZE];
float reduce_out[REDUCE_SIZE];
float head_out[NUM_CLASSES_REAL];

// ReLU Activation Function
float relu(float x) {
    return (x > 0.0f) ? x : 0.0f;
}

// Phase 2: Run a single sample forward through the entire CNN
int run_cnn_forward(int sample_idx) {
    
    // Pointer to the current test sample (shape: [9 channels][128 timesteps])
    // The flattened data is: sample_idx * (9 * 128)
    const float* input_sample = &Test_Input_Data[sample_idx * CONV1_IN * TIME_STEPS_IN];

    // ==========================================
    // 1. CONV1D (32 filters, kernel 3, pad 1) + ReLU
    // ==========================================
    for (int oc = 0; oc < CONV1_CH; oc++) {
        for (int t = 0; t < TIME_STEPS_IN; t++) {
            float sum = B_Conv1[oc];
            for (int ic = 0; ic < CONV1_IN; ic++) {
                for (int k = 0; k < 3; k++) {
                    int t_in = t + k - 1; // padding=1 means we shift by -1
                    float val = (t_in >= 0 && t_in < TIME_STEPS_IN) ? input_sample[ic * TIME_STEPS_IN + t_in] : 0.0f;
                    // Weights shape: [OUT_CH, IN_CH, KERNEL]
                    float w = W_Conv1[(oc * CONV1_IN * 3) + (ic * 3) + k];
                    sum += val * w;
                }
            }
            conv1_out[oc][t] = relu(sum);
        }
    }

    // ==========================================
    // 2. MAXPOOL1D (kernel 2, stride 2)
    // ==========================================
    for (int oc = 0; oc < CONV1_CH; oc++) {
        for (int t = 0; t < POOL1_STEPS; t++) {
            float val1 = conv1_out[oc][t * 2];
            float val2 = conv1_out[oc][t * 2 + 1];
            pool1_out[oc][t] = (val1 > val2) ? val1 : val2;
        }
    }

    // ==========================================
    // 3. CONV2D (64 filters, kernel 3, pad 1) + ReLU
    // ==========================================
    for (int oc = 0; oc < CONV2_CH; oc++) {
        for (int t = 0; t < POOL1_STEPS; t++) {
            float sum = B_Conv2[oc];
            for (int ic = 0; ic < CONV1_CH; ic++) {
                for (int k = 0; k < 3; k++) {
                    int t_in = t + k - 1;
                    float val = (t_in >= 0 && t_in < POOL1_STEPS) ? pool1_out[ic][t_in] : 0.0f;
                    float w = W_Conv2[(oc * CONV1_CH * 3) + (ic * 3) + k];
                    sum += val * w;
                }
            }
            conv2_out[oc][t] = relu(sum);
        }
    }

    // ==========================================
    // 4. MAXPOOL1D (kernel 2, stride 2)
    // ==========================================
    for (int oc = 0; oc < CONV2_CH; oc++) {
        for (int t = 0; t < POOL2_STEPS; t++) {
            float val1 = conv2_out[oc][t * 2];
            float val2 = conv2_out[oc][t * 2 + 1];
            pool2_out[oc][t] = (val1 > val2) ? val1 : val2;
        }
    }

    // ==========================================
    // 5. FLATTEN
    // ==========================================
    // PyTorch view(batch, -1) flattens [Channels, Time]
    for (int oc = 0; oc < CONV2_CH; oc++) {
        for (int t = 0; t < POOL2_STEPS; t++) {
            flatten_out[oc * POOL2_STEPS + t] = pool2_out[oc][t];
        }
    }

    // ==========================================
    // 6. FC_REDUCE (Linear 2048 -> 128) + ReLU
    // ==========================================
    for (int i = 0; i < REDUCE_SIZE; i++) {
        float sum = B_Reduce[i];
        for (int j = 0; j < FLATTEN_SIZE; j++) {
            // W_Reduce shape: [128, 2048]
            sum += flatten_out[j] * W_Reduce[i * FLATTEN_SIZE + j];
        }
        reduce_out[i] = relu(sum);
    }

    // ==========================================
    // 7. FC_HEAD (Linear 128 -> 6)
    // ==========================================
    // Note: W_Head_Init was exported as Transposed [128, 8] for the FPGA,
    // so we access it as [j * 8 + i] here!
    for (int i = 0; i < NUM_CLASSES_REAL; i++) {
        float sum = B_Head_Init[i];
        for (int j = 0; j < REDUCE_SIZE; j++) {
            sum += reduce_out[j] * W_Head_Init[(j * HW_OUTPUTS) + i];
        }
        head_out[i] = sum;
    }

    // ==========================================
    // 8. ARGMAX
    // ==========================================
    int best_class = 0;
    float max_score = head_out[0];
    for (int i = 1; i < NUM_CLASSES_REAL; i++) {
        if (head_out[i] > max_score) {
            max_score = head_out[i];
            best_class = i;
        }
    }

    return best_class;
}

int main() {
    printf("\n--- Starting Phase 2: CPU-Only CNN Inference ---\n");
    
    int correct_predictions = 0;
    
    // Loop over all test samples for Subject 28
    for (int i = 0; i < TEST_SAMPLES; i++) {
        int predicted_class = run_cnn_forward(i);
        int actual_class = Test_Labels[i];
        
        if (predicted_class == actual_class) {
            correct_predictions++;
        }
        
        if (i % 50 == 0) {
            printf("Processed %d / %d samples...\n", i, TEST_SAMPLES);
        }
    }
    
    float accuracy = ((float)correct_predictions / TEST_SAMPLES) * 100.0f;
    printf("\nPhase 2 Complete!\n");
    printf("Total Samples: %d\n", TEST_SAMPLES);
    printf("Correct Predictions: %d\n", correct_predictions);
    printf("Subject 28 Accuracy: %.2f%%\n", accuracy);
    
    // If the accuracy matches exactly what PyTorch reported (84.82%), we win Phase 2!
    
    return 0;
}
