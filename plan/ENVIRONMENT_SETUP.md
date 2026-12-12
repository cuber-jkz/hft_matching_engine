# 《极速撮合引擎开发环境一站式配置指南 (WSL2 + Ubuntu 22.04)》

> **目标**：打造一套专用于 **QDev 低延迟 C++20 开发、硬件性能剖析（perf）、编译优化与基准测试** 的终极环境。
> **原则**：一次配置完毕，后续 8 周全程专注写代码与调优，无需反复折腾环境。

---

## 阶段一：Windows 宿主机基础环境（5 分钟）

### 1. 确保 CPU 虚拟化已开启
- 按 `Ctrl + Shift + Esc` 打开任务管理器 -> **性能** -> **CPU**。
- 查看右下角 **虚拟化** 是否显示为 **“已启用”**。如果未启用，需重启电脑进入 BIOS 开启 `Intel Virtual Technology (VT-x)` 或 `AMD-V / SVM`。

### 2. 一键安装 WSL2 和 Ubuntu-22.04
按 `Win + X`，以 **管理员身份打开 PowerShell**，执行：
```powershell
wsl --install -d Ubuntu-22.04
```
> **说明**：安装完毕后若提示重启，请重启电脑。重启后会自动弹出黑色 Ubuntu 控制台，按提示输入你的 **Linux 用户名（全小写字母）** 和 **密码**（输入密码时光标不会移动，输完直接回车即可）。

### 3. 配置 WSL2 性能参数文件 (`.wslconfig`)
为了让 WSL2 充分发挥物理 CPU/内存性能并开启硬件性能计数器，在 Windows 用户主目录下创建配置文件：
1. 按 `Win + R` 输入 `%USERPROFILE%` 回车。
2. 在打开的文件夹中新建文件 `.wslconfig`（注意文件名前面有个点，且**不要有 `.txt` 后缀**），填入以下配置：

```ini
[wsl2]
# 分配 CPU 逻辑核心数（建议设为你物理 CPU 线程数的一半以上，如 6 或 8）
processors=6

# 分配内存大小（建议物理内存的 50%，如 16G 内存设 8GB）
memory=8GB

# 分配交换空间
swap=4GB

# 关闭内存自动回收导致的瞬时卡顿
pageReporting=false
```

> [!WARNING]
> **WSL2 不支持 PMU 硬件计数器**：Hyper-V 不向 WSL2 暴露 CPU 的 PMU，`perf stat -e cycles,instructions` 会全部显示 `<not supported>`（2026-12-09 实测）。任何 `.wslconfig` 选项（包括 `nestedVirtualization`）都无法开启。硬件级度量请使用 **阶段五：T480s 度量机**。

3. **使配置生效**：在 Windows PowerShell 中运行以下命令重启 WSL：
```powershell
wsl --shutdown
```
然后再重新打开 Ubuntu 终端。

---

## 阶段二：WSL2 (Ubuntu) 工具链一键自动化安装（10 分钟）

进入 Ubuntu 终端，直接复制以下整段命令粘贴运行。脚本已针对国内网络和 WSL2 内核特性做了专门容错处理：

```bash
cat << 'EOF' > ~/setup_env.sh
#!/bin/bash
set -e

echo "=== 1. 备份并切换清华大学 APT 镜像源 ==="
sudo cp /etc/apt/sources.list /etc/apt/sources.list.bak
sudo sed -i 's@//.*archive.ubuntu.com@//mirrors.tuna.tsinghua.edu.cn@g' /etc/apt/sources.list
sudo sed -i 's@//.*security.ubuntu.com@//mirrors.tuna.tsinghua.edu.cn@g' /etc/apt/sources.list

echo "=== 2. 更新系统软件包 ==="
sudo apt update && sudo apt upgrade -y

echo "=== 3. 安装核心构建工具、Git、Ninja 与压测依赖库 ==="
sudo apt install -y \
    build-essential \
    cmake \
    ninja-build \
    ccache \
    git \
    curl \
    wget \
    tree \
    htop \
    libgtest-dev \
    libbenchmark-dev

echo "=== 4. 安装 C++20 现代编译器 (GCC 12 & Clang 15) ==="
sudo apt install -y \
    gcc-12 g++-12 \
    clang-15 clang-tools-15 clang-format-15 clang-tidy-15 lld-15 lldb-15

# 设置系统默认 gcc/g++ 指向 12，clang/clang++ 指向 15
sudo update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-12 100 \
    --slave /usr/bin/g++ g++ /usr/bin/g++-12 \
    --slave /usr/bin/gcov gcov /usr/bin/gcov-12

sudo update-alternatives --install /usr/bin/clang clang /usr/bin/clang-15 100 \
    --slave /usr/bin/clang++ clang++ /usr/bin/clang++-15 \
    --slave /usr/bin/clang-format clang-format /usr/bin/clang-format-15 \
    --slave /usr/bin/clang-tidy clang-tidy /usr/bin/clang-tidy-15

echo "=== 5. 安装并修复 WSL2 下的性能分析神器 (perf, valgrind, gdb) ==="
sudo apt install -y \
    gdb \
    valgrind \
    linux-tools-common \
    linux-tools-generic

# 关键修复：解决 WSL2 下运行 perf 报 "perf not found for kernel microsoft-standard-WSL2" 的问题
PERF_BIN=$(find /usr/lib/linux-tools/ -name "perf" | head -n 1)
if [ -n "$PERF_BIN" ]; then
    sudo ln -sf "$PERF_BIN" /usr/local/bin/perf
    echo "✅ 已将 perf 软链接至: /usr/local/bin/perf -> $PERF_BIN"
fi

echo "=== 6. 配置低延迟内核参数 (HugePages 与 perf 权限) ==="
# 避免重复写入 /etc/sysctl.conf
if ! grep -q "vm.nr_hugepages" /etc/sysctl.conf; then
    sudo bash -c 'cat << SYSCTL >> /etc/sysctl.conf
# HFT Matching Engine Low-Latency Settings
vm.nr_hugepages = 256
kernel.perf_event_paranoid = -1
kernel.kptr_restrict = 0
SYSCTL'
fi
sudo sysctl -p || true

# 配置 WSL 启动自动加载 sysctl
if ! grep -q "sysctl -p" /etc/wsl.conf 2>/dev/null; then
    sudo bash -c 'cat << WSLCONF >> /etc/wsl.conf
[boot]
command="sysctl -p"
WSLCONF'
fi

echo "=== 7. 安装 FlameGraph (火焰图工具链，带网络容错) ==="
if [ ! -d "$HOME/tools/FlameGraph" ]; then
    mkdir -p "$HOME/tools"
    git clone --depth=1 https://github.com/brendangregg/FlameGraph.git "$HOME/tools/FlameGraph" || \
        echo "⚠️ GitHub 连接超时，FlameGraph 可在后续阶段随时补充下载，不影响当前开发。"
    if ! grep -q "FlameGraph" ~/.bashrc; then
        echo 'export PATH="$HOME/tools/FlameGraph:$PATH"' >> ~/.bashrc
    fi
fi

echo "=== 8. 初始化项目工程工作区 ==="
mkdir -p ~/projects/hft_matching_engine

echo "=========================================================="
echo "🎉 极速撮合引擎开发环境已全部配置就绪！"
echo "=========================================================="
EOF

chmod +x ~/setup_env.sh
./setup_env.sh
```

---

## 阶段三：开发 IDE 配置（VS Code）

1. **安装 Windows 侧插件**：打开 VS Code，在扩展市场（`Ctrl + Shift + X`）安装：
   - **`WSL`**（微软官方，ID: `ms-vscode-remote.remote-wsl`，必装）
2. **打通 WSL 与 VS Code**：
   在 Ubuntu 终端中进入项目目录：
   ```bash
   cd ~/projects/hft_matching_engine
   code .
   ```
3. **安装 WSL 侧 C++ 插件**（在通过 `code .` 打开的 VS Code 窗口中安装，注意二选一即可，避免冲突）：
   - **必装**：`CMake Tools`（ID: `ms-vscode.cmake-tools`）
   - **代码补全与调试**：直接安装微软官方 `C/C++ Extension Pack`（ID: `ms-vscode.cpptools-extension-pack`）即可（新手最稳妥，无需额外配置）。

---

## 阶段四：验证检查清单（Checklist）

在 Ubuntu 终端中执行以下一条汇总验证命令：

```bash
echo "--- 1. G++ ---" && g++ --version | head -n 1 && \
echo "--- 2. Clang++ ---" && clang++ --version | head -n 1 && \
echo "--- 3. CMake & Ninja ---" && cmake --version | head -n 1 && ninja --version && \
echo "--- 4. Perf ---" && /usr/local/bin/perf --version && \
echo "--- 5. HugePages ---" && grep HugePages_Total /proc/meminfo
```

### 预期合格标准：
1. `g++` 显示 `12.x.x`
2. `clang++` 显示 `15.x.x`
3. `cmake` 显示 `3.22.x`，`ninja` 显示 `1.10.x`
4. `perf` 正常打印 `perf version 5.15.x`（无报错）
5. `HugePages_Total` 显示 `256`

只要这 5 项输出正常，你的 WSL2 开发机就配置完成了（`perf` 在 WSL2 中只能使用软件事件）。

---

## 阶段五：T480s 度量机（VMware Fusion + Ubuntu 22.04 + vPMC）

> **用途**：采集 PMU 硬件计数器（IPC、Cache Miss、分支预测失败）与火焰图，论文所有性能数据均出自这台机器。

### 1. 创建虚拟机
1. VMware Fusion → 新建 → 安装 `ubuntu-22.04.x-desktop-amd64.iso`（或 server 版，更轻量）。
2. **关机状态下**进入：虚拟机设置 → 处理器和内存：
   - vCPU：**4 核**（T480s 为 4 核 8 线程，留余量给 macOS）
   - 内存：**4 GB** 以上
   - 高级选项 → 勾选 **“启用代码分析应用程序（Enable code profiling applications）”**

### 2. 安装工具链（与 WSL2 保持相同版本）
在 VM 内直接复用 **阶段二** 的 `setup_env.sh` 脚本。WSL 相关的部分（`/etc/wsl.conf`）在普通 Ubuntu 中可以忽略。另外：
```bash
# 原生 Ubuntu 内核有对应版本的 perf，安装匹配包即可
sudo apt install -y linux-tools-$(uname -r)
```

### 3. 验收：vPMC 是否透传成功
```bash
perf stat -e cycles,instructions,branch-misses,cache-misses,L1-dcache-load-misses -- ls /
```
- ✅ **成功**：每个事件都有具体数值，并显示 `insn per cycle`。
- ❌ **失败**：显示 `<not supported>`，或勾选后虚拟机**无法开机**。VMware Fusion 12+ 在 macOS Big Sur 及以后运行在 Apple Hypervisor.framework 上，Broadcom 文档提示这种模式下 vPMC 可能不可用。这时改用下面的 Plan B。

### 4. Plan B：Ubuntu Live USB 原生启动（不用重装系统）
1. 用 Rufus / balenaEtcher 把 Ubuntu 22.04 ISO 写入 U 盘（≥ 8 GB）。
2. T480s 开机按 `F12` 选择从 U 盘启动 → “Try Ubuntu”。
3. 联网后执行 `sudo apt install -y build-essential cmake ninja-build g++-12 linux-tools-$(uname -r) git`，拉取代码编译并跑 perf。
4. 结果文件及时拷回 U 盘或推送到远程仓库（Live 模式重启后数据会丢失）。

### 5. 度量纪律（每次采集前检查）
- [ ] 插上电源，macOS 关闭其他重负载程序
- [ ] 使用 `Release` 构建，编译器版本和编译选项与记录一致
- [ ] 先预热，再用 `perf stat -r 10` 重复采集，报告中位数和标准差
- [ ] 把 `lscpu`、`uname -r`、Fusion 与 macOS 版本写入 `docs/results/machine_info.txt`
