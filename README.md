# 🚀 Edge Transfer Learning on a Custom Systolic Array

![Zynq FPGA](https://img.shields.io/badge/Platform-Xilinx_Zynq_SoC-blue.svg)
![Verilog](https://img.shields.io/badge/Hardware-SystemVerilog-orange.svg)
![C](https://img.shields.io/badge/Software-Baremetal_C-lightgray.svg)
![Status](https://img.shields.io/badge/Status-Verified_On_Hardware-success.svg)

This repository contains the complete hardware and software stack for **Personalized Edge Transfer Learning** using a custom-designed **8x8 Systolic Array** hardware accelerator deployed on a Xilinx Zynq FPGA.

The project demonstrates accelerating the Backward Pass (gradient descent) of a 1D-CNN (Convolutional Neural Network) on the FPGA PL (Programmable Logic), achieving a massive speedup over the embedded ARM Cortex-A9 processor.

---

## 🌟 Key Achievements
- Designed a custom **8x8 Systolic Array** in SystemVerilog.
- Packaged the accelerator into an AXI-Stream IP and deployed it in a Vivado Block Design with 3 DMA engines.
- Achieved **10x Speedup** over the ARM CPU for 1024x1024 floating-point matrix multiplications.
- Deployed a **1D-CNN** for Human Activity Recognition (HAR), successfully fine-tuning the Dense Head natively on the edge device to personalize the model for a specific human subject (Subject 28).
- Model reached **98.95% accuracy** on the edge in just 5 Epochs!

---

## 🏗️ System Architecture

### Hardware (Programmable Logic)
The core of the accelerator is an **8x8 Systolic Array** capable of continuous, streaming Matrix Multiplication (MAC operations). 
- **Processing Elements (PEs):** 64 specialized FP32 MAC units.
- **Data Flow:** The `A` matrix streams horizontally across rows, while the `B` matrix streams vertically down columns (Column-Major).
- **Interface:** AXI-Stream interfaces connected to 3 distinct `AXI DMA` IPs to fetch and push data simultaneously from DDR memory without CPU intervention.
- **Clocking:** Operates entirely in a dedicated 100MHz clock domain.

### Software (Processing System)
The Zynq ARM Cortex-A9 executes a baremetal C application that orchestrates the AI pipeline:
1. **Frozen CNN Feature Extractor:** Computes the convolutional and pooling layers natively on the CPU.
2. **DMA Orchestration:** Flushes the L1/L2 caches and commands the DMA engines to burst data into the Systolic Array.
3. **Loss & Gradients:** Computes Cross-Entropy loss and the error gradient (`dScores`).
4. **Hardware Backward Pass:** The Systolic Array computes the massive `[128x1] * [1x8] = [128x8]` gradient matrix in a single continuous stream taking barely a few hundred hardware cycles!
5. **Weight Update:** The CPU updates the weights using standard Gradient Descent.

---

## ⏱️ Hardware Benchmarks & Profiling

We heavily profiled the accelerator using the internal **AXI Timer** (`xtmrctr`) running natively in the PL clock domain.

| Metric | CPU (ARM Cortex-A9) | FPGA (Custom Systolic Array) |
| :--- | :--- | :--- |
| **8x8 Matrix Multiplication** | 2,506,586 CPU Cycles | **776 PL Clock Cycles** |
| **1024x1024 Streaming Time** | ~167.18 seconds | **~16.41 seconds** |
| **Throughput (GFLOPS)** | 0.01 GFLOPS | **0.13 GFLOPS** |

> **🔥 Why is 1024x1024 so fast? (Overhead Amortization)**
> A single 8x8 block takes ~500 cycles of AXI DMA memory setup overhead for only ~30 cycles of math. However, by packing the matrices into massive `256-row Ribbons`, we stream the data continuously. The DMA setup overhead is amortized, allowing the Systolic Array to run at near 100% utilization!

---

## 🧠 Personalized Transfer Learning Results

The model was pre-trained on a generic population but fine-tuned specifically for **Subject 28** entirely on the edge device without cloud connectivity.

```text
Epoch 01 | Loss: 0.1873 | Accuracy: 94.76%    
Epoch 02 | Loss: 0.0822 | Accuracy: 97.91%    
Epoch 03 | Loss: 0.0619 | Accuracy: 98.69%    
Epoch 04 | Loss: 0.0584 | Accuracy: 98.95%    
Epoch 05 | Loss: 0.0551 | Accuracy: 98.95%    

Transfer Learning Complete! Model successfully personalized!
```

---

## 📂 Project Structure
- `/hdl/` - SystemVerilog source code and testbenches for the Systolic Array and PEs.
- `/ip_repo/` - The packaged AXI-Stream IP ready for Vivado Block Designs.
- `/software/` - The Vitis C Baremetal applications, including the `benchmark.c` and `har_fpga_transfer.c` scripts.
- `/factory_model_training.py` - The PyTorch script used to generate the pre-trained `W_Head_Init` frozen weights.

---

*Project developed using Xilinx Vivado and Vitis on the Zynq-7000 SoC architecture.*
