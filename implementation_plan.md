# SEA Systolic Array: Project Extension Proposals

## Executive Summary

You have a **proven, physically deployed** 8×8 FP32 systolic array on a ZedBoard with:
- SEA (Sign-Separated Accumulation) for resource-efficient FP32 MAC
- Weight-stationary dataflow with Matrix D accumulation from top
- AXI4-Stream wrapper with 3 DMA engines
- Zero-Copy DMA software achieving 10× speedup on large GEMM
- Pipelined PEs achieving timing closure at ~110 MHz

The key differentiator is **FP32 precision on a resource-constrained edge FPGA**, which uniquely enables **on-device training** — something INT8 inference accelerators fundamentally cannot do.

Below are 5 proposals, each evaluated across 10 dimensions, followed by final rankings.

---

## Proposal 1: On-Device Backpropagation for MNIST

### 1. Research Novelty & Motivation
Implement the full training loop (forward pass → loss computation → backward pass → weight update) entirely on the ZedBoard. The novelty is demonstrating that an SEA-based systolic array can perform **end-to-end neural network training** on a low-power edge FPGA — something typically reserved for GPUs. Most FPGA accelerator papers only demonstrate inference; showing training on the same hardware is a significant differentiator.

### 2. How the Existing SEA Systolic Array Is Utilized
The backward pass is mathematically just more matrix multiplications:
- **Gradient of loss w.r.t. output**: `dL/dZ2 = softmax(Z2) - one_hot(label)` → CPU computes this (element-wise)
- **Gradient of W2**: `dW2 = Hidden^T × dL/dZ2` → **Systolic Array** (transpose Hidden, stream through)
- **Gradient of Hidden**: `dHidden = dL/dZ2 × W2^T` → **Systolic Array** (transpose W2, stream through)
- **Apply ReLU derivative**: `dHidden *= (Hidden > 0)` → CPU (element-wise mask)
- **Gradient of W1**: `dW1 = Input^T × dHidden` → **Systolic Array**
- **Weight update**: `W -= learning_rate * dW` → CPU (element-wise)

Every heavy GEMM operation in backprop uses your existing hardware. The CPU only handles element-wise operations (softmax, ReLU derivative, weight update).

### 3. Required Hardware & Software Modifications
- **Hardware**: **None.** The systolic array computes `C = A×B + D` regardless of whether the matrices represent forward activations or backward gradients.
- **Software**: Write new C functions:
  - `Softmax_CrossEntropy_Loss()` — CPU-only, element-wise
  - `ReLU_Derivative()` — CPU-only, element-wise mask
  - `Transpose_And_Prepack()` — rearranges a matrix into pre-packed ribbons with transposed layout
  - `SGD_Update()` — `W[i] -= lr * dW[i]`, CPU-only
  - `Backward_Pass()` — orchestrates the 3 GEMM calls above via DMA

### 4. Training vs Inference Requirements
This **is** the training project. Forward pass (already done) + backward pass + weight update = one training epoch. You would run multiple epochs over the MNIST batch to demonstrate convergence.

### 5. FPGA Resource Implications
**Zero additional FPGA resources.** The exact same bitstream is used. All changes are purely in C software.

### 6. Dataset Recommendations
**MNIST** (already loaded into `weights.h` as `Input_Images`). You already have 256 images. For training, you would need to also embed the `True_Labels` array (already present) and use it to compute loss.

### 7. Implementation Complexity: **Medium**
- The math is well-understood (standard backprop)
- The hardware is unchanged
- The main challenge is correctly transposing and pre-packing matrices for the backward GEMM calls, and debugging the gradient flow

### 8. Expected Research Value: **Very High**
"On-device FP32 neural network training on an edge FPGA using Sign-Separated Accumulation" is a strong, novel contribution. Very few papers demonstrate training on edge FPGAs.

### 9. Resume Value: **Very High**
Shows mastery of both hardware acceleration AND machine learning theory (backpropagation, gradient descent). This is exactly what companies like NVIDIA, Google TPU, and AMD Xilinx look for.

### 10. Probability of Success in 15 Days: **85%**
The hardware is done. The forward pass is done. You need to write ~200 lines of C for the backward pass and debug the gradient math. The biggest risk is subtle numerical bugs in the gradient computation.

---

## Proposal 2: Federated Learning Simulation on Edge

### 1. Research Novelty & Motivation
Simulate a **Federated Learning** scenario where 2-4 "virtual clients" each train on a different subset of MNIST data locally on the ZedBoard, then average their weight updates. This demonstrates privacy-preserving distributed training at the edge. The novelty is combining SEA hardware acceleration with the Federated Averaging (FedAvg) algorithm on a single FPGA.

### 2. How the Existing SEA Systolic Array Is Utilized
Each virtual client runs the full forward + backward pass through the systolic array (same as Proposal 1). The array accelerates the GEMM operations for each client's local training. Between rounds, the CPU averages the weight matrices.

### 3. Required Hardware & Software Modifications
- **Hardware**: None (same bitstream)
- **Software**: Requires Proposal 1 (backprop) as a prerequisite, plus:
  - Partition `Input_Images` into N client subsets
  - Run N sequential training rounds
  - Implement `FedAvg()` — element-wise averaging of weight matrices on CPU
  - Track per-client and global accuracy

### 4. Training vs Inference Requirements
Full training with Federated coordination. Requires backpropagation (Proposal 1) to work first.

### 5. FPGA Resource Implications
**Zero additional.** Same bitstream.

### 6. Dataset Recommendations
MNIST, partitioned into 2-4 non-IID subsets (e.g., Client 1 gets digits 0-4, Client 2 gets digits 5-9).

### 7. Implementation Complexity: **Medium-High**
Requires Proposal 1 first, then adds the federated coordination layer.

### 8. Expected Research Value: **Very High**
"FPGA-Accelerated Federated Learning with SEA Systolic Arrays" is extremely publishable. Federated Learning on edge FPGAs is a hot topic with very few physical implementations.

### 9. Resume Value: **Exceptional**
Federated Learning + FPGA + Hardware Acceleration covers three of the hottest areas in industry.

### 10. Probability of Success in 15 Days: **60%**
Depends on completing Proposal 1 first (~5 days), then adding the federated layer (~5 days), then debugging and benchmarking (~5 days). Tight but feasible.

---

## Proposal 3: Continual Learning for Anomaly Detection

### 1. Research Novelty & Motivation
Build an anomaly detection system where the FPGA continuously learns the "normal" distribution of sensor data (e.g., vibration/temperature readings) and flags anomalies in real-time. The model is periodically fine-tuned on new data without forgetting old patterns. This is **the direction you mentioned you were considering**.

### 2. How the Existing SEA Systolic Array Is Utilized
The core model is an **Autoencoder** (a neural network that learns to compress and reconstruct its input). If the reconstruction error is high, the input is anomalous.
- **Forward pass** (Encoder + Decoder): Multiple GEMM layers through the systolic array
- **Fine-tuning** (Backward pass): Same GEMM-based backpropagation as Proposal 1
- The array handles all the heavy matrix multiplication for both inference and continual learning

### 3. Required Hardware & Software Modifications
- **Hardware**: None (same bitstream)
- **Software**:
  - Implement backpropagation (Proposal 1 prerequisite)
  - Implement an Autoencoder architecture (Input → Bottleneck → Reconstruction)
  - Implement MSE (Mean Squared Error) loss for reconstruction
  - Add anomaly threshold logic
  - Implement Elastic Weight Consolidation (EWC) or simple replay buffer to prevent catastrophic forgetting

### 4. Training vs Inference Requirements
**Both.** The system alternates between inference (detect anomalies) and fine-tuning (adapt to new normal patterns). This is the essence of continual learning.

### 5. FPGA Resource Implications
**Zero additional.** Same bitstream. The autoencoder is just a different set of weight matrices streamed through the same array.

### 6. Dataset Recommendations
- **NASA Bearing Dataset** (vibration data from industrial bearings, publicly available, small enough for ZedBoard)
- **MNIST as anomaly** (train on digits 0-4 as "normal", then digits 5-9 are "anomalous")
- **Synthetic sensor data** (generate simple time-series with injected anomalies)

### 7. Implementation Complexity: **High**
Requires: backpropagation + autoencoder architecture + anomaly detection logic + continual learning mechanism. Many moving parts.

### 8. Expected Research Value: **Very High**
"Edge FPGA-Accelerated Continual Learning for Real-Time Anomaly Detection using SEA Architecture" is a very strong paper title. Combines multiple hot topics.

### 9. Resume Value: **Very High**
Industrial IoT + Edge AI + Continual Learning + FPGA = extremely attractive to employers.

### 10. Probability of Success in 15 Days: **45%**
This is the most ambitious proposal. You need backprop working first, then an autoencoder, then anomaly detection, then continual learning. High risk of running out of time before getting clean results.

---

## Proposal 4: Hardware-Accelerated Matrix Decomposition (SVD/PCA)

### 1. Research Novelty & Motivation
Implement **Power Iteration** or **QR Decomposition** on the systolic array to compute Principal Component Analysis (PCA) or Singular Value Decomposition (SVD) at the edge. This pivots the array away from neural networks entirely and into **scientific computing and signal processing**, demonstrating that the SEA architecture is a general-purpose FP32 linear algebra engine, not just a DNN accelerator.

### 2. How the Existing SEA Systolic Array Is Utilized
Power Iteration for computing the dominant eigenvector/singular vector:
1. Start with random vector `v`
2. Compute `w = A × v` → **Systolic Array**
3. Compute `v = A^T × w` → **Systolic Array** (transpose A)
4. Normalize `v` → CPU
5. Repeat until convergence

Each iteration is just two matrix-vector multiplications (which are degenerate cases of matrix-matrix multiplication).

### 3. Required Hardware & Software Modifications
- **Hardware**: None
- **Software**:
  - `Power_Iteration()` — loop calling the systolic array with matrix and vector
  - `QR_Decomposition()` — Gram-Schmidt using repeated GEMM
  - `Normalize_Vector()` — CPU square root and division
  - Benchmark against ARM CPU implementation

### 4. Training vs Inference Requirements
**Neither.** This is pure linear algebra. No neural network involved. This exploits the FP32 precision for scientific accuracy.

### 5. FPGA Resource Implications
**Zero additional.** Same bitstream.

### 6. Dataset Recommendations
- Synthetic random matrices of various sizes
- Small image datasets for PCA dimensionality reduction demo
- Sensor covariance matrices for vibration analysis

### 7. Implementation Complexity: **Low-Medium**
The algorithms are mathematically simpler than backpropagation. The main challenge is adapting matrix-vector operations to work efficiently with the 8×8 tiling scheme.

### 8. Expected Research Value: **Medium**
Less novel than the training proposals, but demonstrates versatility of the SEA architecture. Better suited as a secondary contribution or a section within a larger paper.

### 9. Resume Value: **Medium-High**
Shows understanding of numerical linear algebra and scientific computing on FPGAs. Attractive for HPC and signal processing roles.

### 10. Probability of Success in 15 Days: **95%**
Very low risk. The algorithms are simple, well-documented, and require no changes to the hardware.

---

## Proposal 5: Quantization-Aware Training (QAT) Pipeline

### 1. Research Novelty & Motivation
Use your FP32 array to **train a model with quantization-aware training**, then export the quantized INT8 weights. The pitch: "We use FP32 hardware to train a model that simulates INT8 arithmetic during the forward pass, producing a deployment-ready quantized model without needing a cloud GPU." This bridges the gap between your FP32 training hardware and the INT8 inference world.

### 2. How the Existing SEA Systolic Array Is Utilized
QAT involves:
1. **Forward pass**: Multiply with FP32 weights, but apply a quantize→dequantize operation (fake quantization) to simulate INT8 arithmetic → **Systolic Array** for GEMM, CPU for fake-quant
2. **Backward pass**: Compute gradients in full FP32 precision (the "straight-through estimator") → **Systolic Array** for GEMM
3. **Weight update**: Update FP32 master weights → CPU

The systolic array is essential for both the forward and backward GEMM operations, and the FP32 precision is critical for the gradient computation.

### 3. Required Hardware & Software Modifications
- **Hardware**: None
- **Software**: Requires Proposal 1 (backprop) plus:
  - `Fake_Quantize()` — clamp, scale, round, dequantize (CPU element-wise)
  - `Straight_Through_Estimator()` — pass gradients through unchanged
  - Export final INT8 weights to a file

### 4. Training vs Inference Requirements
Full FP32 training with simulated INT8 inference. Demonstrates why FP32 training hardware matters even in an INT8 deployment world.

### 5. FPGA Resource Implications
**Zero additional.** Same bitstream.

### 6. Dataset Recommendations
MNIST. Compare accuracy of: (a) FP32-trained model, (b) post-training quantized model, (c) QAT-trained model.

### 7. Implementation Complexity: **Medium-High**
Requires backprop first, plus the fake quantization layer and straight-through estimator.

### 8. Expected Research Value: **High**
"Edge FPGA-Based Quantization-Aware Training using SEA Architecture" is novel and practical. Shows the FP32 array has a concrete role in the INT8 deployment pipeline.

### 9. Resume Value: **High**
QAT is an extremely in-demand skill at companies deploying edge AI (Qualcomm, MediaTek, Apple Neural Engine teams).

### 10. Probability of Success in 15 Days: **55%**
Requires getting backprop working cleanly first. QAT adds moderate complexity on top.

---

## Proposal 6: Edge Transfer Learning for Personalized Human Activity Recognition (HAR)

### 1. Research Novelty & Motivation
Deploy a **pre-trained** Human Activity Recognition (HAR) model on the ZedBoard, then **fine-tune only the classifier head on-device** to personalize the model for a specific user's unique movement patterns. This is exactly how **every smartwatch on the planet** works (Apple Watch, Fitbit, Galaxy Watch): a generic activity model is shipped from the factory, then silently adapts to the wearer over time.

The novelty is demonstrating **FPGA-accelerated transfer learning** for a real-world, commercially deployed application — not a toy dataset like MNIST, but the industry-standard **UCI HAR dataset** (smartphone accelerometer/gyroscope data from 30 real subjects).

### 2. How the Existing SEA Systolic Array Is Utilized
The transfer learning pipeline splits the model into two parts:

**Part A — Frozen Feature Extractor (CPU-only):**
A small 2-layer MLP (561 → 256 → 128) is pre-trained in PyTorch on a PC using data from subjects 1-21 (the "generic population"). The trained weights are exported to `weights.h` and burned into the ZedBoard. During inference and fine-tuning, the CPU runs this frozen part — it is never updated.

**Part B — Trainable Classifier Head (Systolic Array):**
A lightweight fully-connected layer (128 → 6 classes) sits on top. This is the layer we fine-tune on-device.
- **Forward pass**: `Scores = Features × W_head + bias` → **Systolic Array** GEMM
- **Backward pass**: `dW_head = Features^T × dL/dScores` → **Systolic Array** GEMM
- **Weight update**: `W_head -= lr * dW_head` → CPU element-wise

The systolic array accelerates both the forward inference and backward training of the classifier head. The frozen feature extractor only does forward passes on the CPU.

### 3. Required Hardware & Software Modifications
- **Hardware**: **None.** Same bitstream.
- **Software (Python, on PC)**:
  - Download and preprocess the UCI HAR dataset (561 pre-computed features per sample)
  - Train the 2-layer feature extractor on subjects 1-21
  - Export the frozen weights and the test subject's data to C header files
- **Software (C, on ZedBoard)**:
  - Implement backpropagation for the classifier head (Proposal 1 prerequisite, but only for 1 small layer)
  - `Frozen_Forward()` — CPU runs the frozen feature extractor
  - `Finetune_Head()` — Systolic array trains the classifier head
  - Compare accuracy before and after fine-tuning on a held-out subject (e.g., subject 25)

### 4. Training vs Inference Requirements
**Both.** This is the quintessential transfer learning setup:
- **Pre-training** (offline, on PC): Train the feature extractor on the "generic" subjects
- **Fine-tuning** (on-device, on ZedBoard): Adapt the classifier head to a specific user
- **Inference** (on-device): Classify activities in real-time after fine-tuning

The FP32 precision is critical during fine-tuning because the classifier head gradients can be very small.

### 5. FPGA Resource Implications
**Zero additional.** Same bitstream. The classifier head is a single FC layer — much smaller than the MNIST network.

### 6. Dataset Recommendations
**UCI HAR (Human Activity Recognition Using Smartphones)** — the gold standard:
- **10,299 samples** from 30 real subjects
- **561 pre-computed features** per sample (time-domain and frequency-domain from accelerometer + gyroscope)
- **6 activity classes**: Walking, Walking Upstairs, Walking Downstairs, Sitting, Standing, Laying
- Naturally partitioned by subject ID, perfect for simulating "generic model → personalized model"
- Tiny memory footprint: 561 features × 10K samples × 4 bytes = ~23 MB (easily fits in ZedBoard's 512 MB DDR3)

Alternative: **WISDM** (Wireless Sensor Data Mining) or **PAMAP2** for multi-sensor wearable data.

### 7. Implementation Complexity: **Medium**
The model architecture (MLP with frozen layers) is almost identical to your existing MNIST code. The main new work is:
- Python script to preprocess UCI HAR and export features/weights
- Implementing partial backprop (only the head layer, not the frozen layers)
- Cross-subject evaluation protocol

### 8. Expected Research Value: **Very High**
"FPGA-Accelerated Transfer Learning for Personalized Human Activity Recognition using SEA Systolic Arrays" is an extremely strong paper title. It combines:
- A real-world, commercially deployed application (wearable activity tracking)
- A genuine machine learning technique (transfer learning with layer freezing)
- Hardware acceleration with a novel architecture (SEA)
- Quantitative results on a standard benchmark (UCI HAR)

### 9. Resume Value: **Exceptional**
This project demonstrates:
- Understanding of transfer learning (the dominant deployment paradigm in industry)
- Edge AI / TinyML deployment skills
- FPGA hardware acceleration
- Working with real sensor data (not just MNIST)
- End-to-end ML pipeline: data preprocessing → pre-training → deployment → fine-tuning → evaluation

Every wearable and mobile AI team (Apple, Qualcomm, Google, Samsung, Fitbit) hires for exactly this skill set.

### 10. Probability of Success in 15 Days: **75%**
- Days 1-3: Python preprocessing of UCI HAR + pre-train feature extractor
- Days 4-7: Implement backprop for classifier head on ZedBoard (simplified version of P1 — only 1 layer instead of 2)
- Days 8-10: Fine-tuning experiments across subjects, collect accuracy metrics
- Days 11-12: Benchmarking (HW vs SW speedup, per-subject accuracy improvement)
- Days 13-15: Documentation and paper outline

Lower risk than full P1 because you only need to backprop through 1 small layer (128 → 6) instead of the full 2-layer MNIST network.

---

## Summary Comparison Table

| Criterion | P1: Backprop | P2: Federated | P3: Anomaly | P4: SVD/PCA | P5: QAT | P6: Transfer Learning HAR |
|---|---|---|---|---|---|---|
| Research Novelty | ★★★★ | ★★★★★ | ★★★★★ | ★★★ | ★★★★ | ★★★★★ |
| Uses Existing HW | ★★★★★ | ★★★★★ | ★★★★★ | ★★★★ | ★★★★★ | ★★★★★ |
| HW Changes Needed | None | None | None | None | None | None |
| Implementation Complexity | Medium | Med-High | High | Low-Med | Med-High | Medium |
| Research Value | Very High | Very High | Very High | Medium | High | Very High |
| Resume Value | Very High | Exceptional | Very High | Med-High | High | Exceptional |
| P(Success in 15d) | **85%** | 60% | 45% | **95%** | 55% | **75%** |
| Prerequisite | None | P1 | P1 | None | P1 | P1 |

---

## Detailed Assessment

| S. No | Project Name | S/W Tools | H/W Tools | My Skill Gaps | Difficulty | Effort Required | RTL Modifications | % Relevance to NVIDIA, TI, Qualcomm, AMD etc. |
|---|---|---|---|---|---|---|---|---|
| 1 | On-Device Backpropagation | Vitis SDK (Baremetal C), Python (validation), UART terminal | ZedBoard (Zynq-7020), existing bitstream | Backprop math in C (matrix transpose packing, softmax, cross-entropy loss), gradient debugging | Medium | ~5-7 days | **None.** Same bitstream. `C = A×B + D` computes both forward and backward GEMM identically. | **90%** — Core competency at NVIDIA (cuDNN backprop kernels), Google (TPU training), AMD (ROCm), Intel (Habana). Every hardware team needs engineers who understand training datapaths. |
| 2 | Federated Learning Simulation | Vitis SDK (C), Python (plotting convergence curves), UART | ZedBoard, existing bitstream | Federated Averaging (FedAvg) algorithm, non-IID data partitioning, convergence analysis | Medium-High | ~10-12 days (includes P1) | **None.** Same bitstream. Federated coordination is purely a software orchestration layer. | **85%** — Extremely relevant to Qualcomm (on-device learning for mobile), Apple (differential privacy), Google (GBoard federated keyboard), TI (edge IoT). |
| 3 | Continual Anomaly Detection | Vitis SDK (C), Python (dataset prep, plotting ROC curves), UART | ZedBoard, existing bitstream | Autoencoder architecture design, MSE loss, anomaly threshold tuning, Elastic Weight Consolidation (EWC) or replay buffers | High | ~12-15 days (includes P1) | **None.** Same bitstream. Autoencoder is just different weight matrices streamed through the same array. | **80%** — Relevant to TI (industrial IoT predictive maintenance), Siemens, Bosch, edge AI startups. Less relevant to GPU companies, more to embedded/industrial. |
| 4 | Matrix Decomposition (SVD/PCA) | Vitis SDK (C), Python (NumPy validation), UART | ZedBoard, existing bitstream | Power iteration algorithm, QR decomposition (Gram-Schmidt), eigenvector convergence criteria, matrix-vector tiling on 8×8 array | Low-Medium | ~3-5 days | **None.** Same bitstream. Matrix-vector multiply is a degenerate case of GEMM that the array handles natively. | **60%** — Relevant to signal processing roles (TI DSP, Analog Devices), radar/lidar companies, HPC centers. Less relevant to pure AI chip teams. |
| 5 | Quantization-Aware Training | Vitis SDK (C), Python (PyTorch QAT validation, INT8 export), UART | ZedBoard, existing bitstream | Fake quantization (scale/zero-point calculation), straight-through estimator, INT8 calibration, comparing FP32 vs INT8 accuracy | Medium-High | ~10-12 days (includes P1) | **None.** Same bitstream. Fake quantization is a CPU-side element-wise operation applied between GEMM calls. | **95%** — Directly relevant to Qualcomm (AI Engine quantization), MediaTek, Apple (CoreML quantization), NVIDIA (TensorRT QAT), AMD (Vitis AI quantization). QAT is the #1 skill edge AI teams hire for. |
| 6 | Transfer Learning for HAR | Vitis SDK (C), Python (PyTorch pre-training, UCI HAR data prep, plotting), UART | ZedBoard, existing bitstream | Transfer learning theory (layer freezing, fine-tuning schedules), UCI HAR dataset preprocessing, cross-domain generalization metrics | Medium | ~8-10 days (includes P1) | **None.** Same bitstream. The frozen feature extractor runs on CPU; only the trainable classifier head uses the systolic array for GEMM. | **92%** — Directly relevant to Apple (Watch activity tracking), Qualcomm (Snapdragon Sense), Google (Pixel motion sense), Samsung (Galaxy health), Fitbit, Garmin. Transfer learning is the #1 deployment paradigm for personalized edge AI. |

### Key Takeaways from the Assessment

> [!TIP]
> **Highest Industry Relevance:** P5 (QAT) at 95% — but it requires P1 as a prerequisite. If you do P1 → P5, you cover both the "training hardware engineer" and "quantization/deployment engineer" skill sets, which is an incredibly rare and valuable combination.

> [!TIP]
> **Lowest Barrier to Entry:** P4 (SVD/PCA) at 3-5 days with no skill gaps beyond basic linear algebra algorithms. Great as a quick win to pad the portfolio while working on the bigger proposals.

> [!IMPORTANT]
> **All 5 proposals require ZERO RTL modifications.** Your existing hardware bitstream is a general-purpose FP32 GEMM engine. The differentiation between training, inference, federated learning, and scientific computing is entirely in the C software you write on the ARM CPU.

---

## Final Rankings

### 🏆 Best Research Impact
1. **P6: Transfer Learning HAR** — Real-world application + transfer learning + edge training = strongest narrative
2. **P2: Federated Learning** — Hottest topic, fewest physical FPGA implementations exist
3. **P3: Continual Anomaly Detection** — Strong application narrative
4. **P1: Backpropagation** — Foundational contribution, enables everything else
5. **P5: QAT Pipeline** — Practical bridge between FP32 training and INT8 deployment
6. **P4: SVD/PCA** — Demonstrates versatility but lower novelty

### 🏆 Best Resume Impact
1. **P6: Transfer Learning HAR** — Covers the exact skill set Apple/Qualcomm/Samsung hire for: edge ML + real sensor data + personalization
2. **P2: Federated Learning** — Covers FPGA + ML + Privacy, extremely in-demand
3. **P1: Backpropagation** — Shows deep understanding of both HW and ML
4. **P3: Continual Anomaly Detection** — Industrial IoT application is compelling
5. **P5: QAT Pipeline** — Directly relevant to edge AI deployment teams
6. **P4: SVD/PCA** — Niche but valuable for HPC/signal processing roles

### 🏆 Highest Likelihood of Success in 15 Days
1. **P4: SVD/PCA** (95%) — Simplest, no backprop prerequisite
2. **P1: Backpropagation** (85%) — Well-scoped, uses existing infrastructure
3. **P6: Transfer Learning HAR** (75%) — Only needs to backprop 1 small layer, not the full network
4. **P2: Federated Learning** (60%) — Feasible if P1 is done in first 5 days
5. **P5: QAT Pipeline** (55%) — Requires clean backprop + additional QAT logic
6. **P3: Continual Anomaly Detection** (45%) — Most moving parts

### 🏆 Strongest Use of Existing SEA Systolic Array
1. **P1: Backpropagation** — Every GEMM in both passes goes through the array
2. **P2: Federated Learning** — Multiple clients × multiple passes = maximum array utilization
3. **P6: Transfer Learning HAR** — Forward + backward GEMM for classifier head, plus frozen forward pass
4. **P5: QAT Pipeline** — Forward + backward GEMM, plus demonstrates FP32's unique role
5. **P3: Continual Anomaly Detection** — Autoencoder forward + backward through array
6. **P4: SVD/PCA** — Uses the array but for simpler matrix-vector ops

### 🏆 Best Path Toward a Publishable Paper
1. **P1 → P6 (Backprop then Transfer Learning HAR)** — "FPGA-Accelerated Transfer Learning for Personalized HAR using SEA" is a complete, immediately publishable story with a real dataset
2. **P1 → P2 (Backprop then Federated)** — "FPGA-Accelerated Federated Learning with SEA" is a strong systems paper
3. **P1 → P3 (Backprop then Anomaly)** — Strong application-driven paper
4. **P1 alone** — Publishable as a short paper / workshop paper
5. **P1 → P5 (Backprop then QAT)** — Good systems paper
6. **P4 alone** — Better as a section in a larger paper than standalone

---

## Recommended Strategy for 15 Days (Updated)

> [!IMPORTANT]
> **Days 1-3: Python Pipeline for UCI HAR**
> Download and preprocess UCI HAR dataset. Pre-train the frozen feature extractor (561 → 256 → 128) in PyTorch on subjects 1-21. Export frozen weights + test subject features to C header files.
>
> **Days 4-7: Implement Backpropagation on ZedBoard (P1, simplified)**
> Implement the backward pass, but only for the classifier head (128 → 6). This is a simplified version of full P1 — one layer instead of two. Verify that fine-tuning improves per-subject accuracy.
>
> **Days 8-10: Cross-Subject Transfer Learning Experiments**
> Run the full pipeline: frozen forward → head training → evaluation. Test on 3-5 held-out subjects. Collect accuracy before vs. after fine-tuning.
>
> **Days 11-12: Benchmarking**
> Measure HW-accelerated fine-tuning time vs. CPU-only fine-tuning. Report speedup, accuracy gain, and power consumption.
>
> **Days 13-15: Paper Outline & Documentation**
> Draft a 2-page extended abstract suitable for a workshop submission (e.g., TinyML Summit, DATE, FPL, or FCCM workshops).

This strategy produces a **complete, publishable story**: "We deployed a pre-trained HAR model on an edge FPGA and used our SEA systolic array to fine-tune it on-device for personalized activity recognition, achieving X% accuracy improvement with Y× speedup over ARM CPU-only fine-tuning."
