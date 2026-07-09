
import os
import urllib.request
import zipfile
import numpy as np
import torch
import torch.nn as nn
import torch.optim as optim
from torch.utils.data import TensorDataset, DataLoader

# ============================================================
# Reproducibility
# ============================================================
torch.manual_seed(42)
np.random.seed(42)
if torch.cuda.is_available():
    torch.cuda.manual_seed_all(42)

# ============================================================
# 1. DOWNLOAD & EXTRACT UCI HAR DATASET
# ============================================================
url = "https://archive.ics.uci.edu/ml/machine-learning-databases/00240/UCI%20HAR%20Dataset.zip"

if not os.path.exists("UCI HAR Dataset"):
    print("Downloading UCI HAR Dataset...")
    urllib.request.urlretrieve(url, "UCI HAR Dataset.zip")
    with zipfile.ZipFile("UCI HAR Dataset.zip", "r") as zip_ref:
        zip_ref.extractall(".")

print("Dataset ready!")

# ============================================================
# 2. LOAD RAW TIME-SERIES DATA
# ============================================================
def load_raw_data(group):
    signals = [
        "body_acc_x_", "body_acc_y_", "body_acc_z_",
        "body_gyro_x_", "body_gyro_y_", "body_gyro_z_",
        "total_acc_x_", "total_acc_y_", "total_acc_z_"
    ]

    path = f"UCI HAR Dataset/{group}/Inertial Signals/"

    data = []

    for sig in signals:
        data.append(np.loadtxt(path + sig + group + ".txt"))

    X = np.stack(data, axis=1)
    y = np.loadtxt(
        f"UCI HAR Dataset/{group}/y_{group}.txt",
        dtype=int
    ) - 1

    subjects = np.loadtxt(
        f"UCI HAR Dataset/{group}/subject_{group}.txt",
        dtype=int
    )

    return X, y, subjects


X_train, y_train, sub_train = load_raw_data("train")
X_test, y_test, sub_test = load_raw_data("test")

X_all = np.concatenate([X_train, X_test])
y_all = np.concatenate([y_train, y_test])
sub_all = np.concatenate([sub_train, sub_test])

train_mask = sub_all <= 21
test_mask = sub_all == 28

X_tr = torch.tensor(X_all[train_mask], dtype=torch.float32)
y_tr = torch.tensor(y_all[train_mask], dtype=torch.long)

X_te = torch.tensor(X_all[test_mask], dtype=torch.float32)
y_te = torch.tensor(y_all[test_mask], dtype=torch.long)

print(f"Training Samples : {len(X_tr)}")
print(f"Subject-28 Samples : {len(X_te)}")

# ============================================================
# 3. MODEL
# ============================================================
class HAR_CNN(nn.Module):

    def __init__(self):
        super().__init__()

        self.conv1 = nn.Conv1d(9, 32, kernel_size=3, padding=1)
        self.pool1 = nn.MaxPool1d(2)

        self.conv2 = nn.Conv1d(32, 64, kernel_size=3, padding=1)
        self.pool2 = nn.MaxPool1d(2)

        self.fc_reduce = nn.Linear(64 * 32, 128)
        self.dropout = nn.Dropout(0.5)

        # Six-class classifier.
        # Export is padded to 8 outputs for FPGA.
        self.fc_head = nn.Linear(128, 6)

    def forward(self, x):

        x = torch.relu(self.conv1(x))
        x = self.pool1(x)

        x = torch.relu(self.conv2(x))
        x = self.pool2(x)

        x = x.view(x.size(0), -1)

        x = torch.relu(self.fc_reduce(x))
        x = self.dropout(x)

        x = self.fc_head(x)

        return x


model = HAR_CNN()

criterion = nn.CrossEntropyLoss()
optimizer = optim.Adam(model.parameters(), lr=1e-3)

# ============================================================
# 4. FACTORY TRAINING
# ============================================================
train_loader = DataLoader(
    TensorDataset(X_tr, y_tr),
    batch_size=64,
    shuffle=True
)

print("\nTraining Factory Model...")

for epoch in range(15):

    model.train()

    running_loss = 0

    for batch_x, batch_y in train_loader:

        optimizer.zero_grad()

        output = model(batch_x)

        loss = criterion(output, batch_y)

        loss.backward()

        optimizer.step()

        running_loss += loss.item()

    print(
        f"Epoch {epoch+1:02d}/15 "
        f"Loss = {running_loss/len(train_loader):.4f}"
    )

# ============================================================
# 5. SAVE FACTORY MODEL
# ============================================================
torch.save(model.state_dict(), "factory_model.pth")
print("\nSaved factory_model.pth")

# ============================================================
# 6. FACTORY ACCURACY (Subject 28 BEFORE PERSONALIZATION)
# ============================================================
model.eval()

correct = 0
total = 0

test_loader = DataLoader(
    TensorDataset(X_te, y_te),
    batch_size=64,
    shuffle=False
)

with torch.no_grad():

    for batch_x, batch_y in test_loader:

        pred = model(batch_x).argmax(dim=1)

        correct += (pred == batch_y).sum().item()
        total += batch_y.size(0)

print(f"\nFactory Accuracy on Subject 28 = {100*correct/total:.2f}%")

# ============================================================
# 7. EXPORT TO C HEADER
# ============================================================
def write_c_array(f, name, tensor):

    arr = tensor.detach().cpu().numpy().flatten()

    f.write(f"float {name}[{len(arr)}] = {{\n")

    for i, val in enumerate(arr):

        f.write(f"{val:.6f}f")

        if i != len(arr)-1:
            f.write(",")

        if (i+1) % 8 == 0:
            f.write("\n")

    f.write("\n};\n\n")


print("\nExporting har_weights.h...")

with open("har_weights.h", "w") as f:

    f.write("#ifndef HAR_WEIGHTS_H\n")
    f.write("#define HAR_WEIGHTS_H\n\n")

    f.write("#define CONV1_OUT 32\n")
    f.write("#define CONV1_IN 9\n")
    f.write("#define CONV2_OUT 64\n")
    f.write("#define CONV2_IN 32\n")
    f.write("#define FEATURE_DIM 128\n")
    f.write("#define NUM_CLASSES 6\n")
    f.write("#define HW_OUTPUTS 8\n")
    f.write(f"#define TEST_SAMPLES {len(X_te)}\n\n")

    write_c_array(f, "W_Conv1", model.conv1.weight)
    write_c_array(f, "B_Conv1", model.conv1.bias)

    write_c_array(f, "W_Conv2", model.conv2.weight)
    write_c_array(f, "B_Conv2", model.conv2.bias)

    write_c_array(f, "W_Reduce", model.fc_reduce.weight)
    write_c_array(f, "B_Reduce", model.fc_reduce.bias)

    head = model.fc_head.weight.detach().cpu().numpy().T
    padded = np.zeros((128,8), dtype=np.float32)
    padded[:, :6] = head

    write_c_array(
        f,
        "W_Head_Init",
        torch.tensor(padded)
    )

    bias = np.zeros(8, dtype=np.float32)
    bias[:6] = model.fc_head.bias.detach().cpu().numpy()

    write_c_array(
        f,
        "B_Head_Init",
        torch.tensor(bias)
    )

    write_c_array(f, "Test_Input_Data", X_te)

    labels = y_te.numpy()

    f.write(f"int Test_Labels[{len(labels)}]={{")

    f.write(",".join(map(str, labels.tolist())))

    f.write("};\n\n")

    f.write("#endif\n")

print("Done.")
