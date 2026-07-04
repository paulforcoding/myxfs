# MyXfs

可加载 XFS 文件系统内核模块。从 Linux 5.14.0-710 内核提取 XFS 代码，重命名符号（`xfs_*` → `myxfs_*`），编译为独立的 `myxfs.ko`，用于教学——可自由添加 `printk`/`kprint` 观察 XFS 内部原理。

- **目标内核**: CentOS Stream 9 — 5.14.0-719.el9.aarch64
- **模块名**: `myxfs`，文件系统类型 `"myxfs"`
- **挂载命令**: `mount -t myxfs /dev/vdb /mnt`
- **教学用途**: 在模块源码中任意添加 `printk`，观察 XFS 的 mount/inode/btree/log/transaction 代码路径

---

## 关于 xfsprogs

不需要复制或修改 xfsprogs 用户态工具（`mkfs.xfs`、`xfs_repair`、`xfs_db`、`xfs_io` 等）。这些工具与内核模块是两个独立层：

- `mkfs.xfs` / `xfs_repair` / `xfs_db`：直接操作块设备，不经过内核模块。系统安装的版本可直接使用。
- `xfs_io` / `xfs_growfs`：通过 ioctl 与内核模块交互。ioctl 号值未变，系统安装的版本可直接使用。
- `mount -t myxfs`：直接通过内核 `mount(2)` 系统调用，不需要用户态 mount helper。

```bash
dnf install xfsprogs   # 安装用户态工具
```
---

## 安装

### 1. 编译模块

```bash
# 在目标机器上（CentOS Stream 9 aarch64）
cd myxfs
make -j4
```

> 需要安装内核开发包：`dnf install kernel-devel kernel-headers make gcc`

### 2. 前置依赖

`myxfs.ko` 仅依赖 `libcrc32c`（内核自带）：

| 模块 | 来源 | 用途 |
|------|------|------|
| `libcrc32c` | 内核自带 | CRC32C 校验 |

### 3. 加入 modules.dep（推荐）

```bash
mkdir -p /lib/modules/$(uname -r)/extra/myxfs
cp myxfs/myxfs.ko /lib/modules/$(uname -r)/extra/myxfs/
depmod -a

# 自动加载依赖
modprobe myxfs

# 验证
lsmod | grep myxfs
cat /proc/filesystems | grep myxfs
```

### 4. 格式化测试磁盘

```bash
# 确认专用磁盘已添加
lsblk

# 格式化为 XFS（需要 xfsprogs）
mkfs.xfs /dev/vdb
```

### 5. 挂载

```bash
mkdir -p /mnt/myxfs
mount -t myxfs /dev/vdb /mnt/myxfs
```

> **不需要** `mount.myxfs` 用户态 helper。XFS 使用 text-based mount options，`mount(2)` 系统调用直接路由到内核模块的 `init_fs_context`。

---

## 教学用法

加载模块后，可在源码中任意添加 `printk` 观察代码路径：

```c
// 例如在 xfs_inode.c 中观察 inode 创建
int myxfs_iget(struct myxfs_mount *mp, ...)
{
    printk(KERN_INFO "myxfs: iget called, ino=%llu\n", ino);
    // ... 原有代码
}
```

重新编译、rsync 到 VM、重新加载模块即可观察：

```bash
make -j4 && cp myxfs.ko /lib/modules/$(uname -r)/extra/myxfs/ && depmod -a
rmmod myxfs && modprobe myxfs
mount -t myxfs /dev/vdb /mnt/myxfs
dmesg | tail -20
```

### 推荐观察点

| 代码路径 | 文件 | 观察内容 |
|----------|------|----------|
| 模块加载 | `xfs_super.c` | `init_myxfs_fs()` — 缓存初始化、fs type 注册 |
| 挂载流程 | `xfs_mount.c` | `myxfs_mount_fs()` — 读 superblock、初始化 AG |
| inode 分配 | `libxfs/xfs_ialloc.c` | `myxfs_dialloc()` — inode 分配算法 |
| 空间分配 | `libxfs/xfs_alloc.c` | `myxfs_alloc_ag_block()` — block 分配 |
| B+树操作 | `libxfs/xfs_btree.c` | `myxfs_btree_*` — B+树查找/插入/删除 |
| 目录操作 | `libxfs/xfs_dir2_*.c` | 目录项查找/插入 |
| 日志系统 | `xfs_log.c` | `myxfs_log_*` — 日志写入/提交 |
| 事务管理 | `xfs_trans.c` | `myxfs_trans_*` — 事务开始/提交 |
| 缓冲区管理 | `xfs_buf.c` | `myxfs_buf_*` — buffer 读写 |
| extent 映射 | `libxfs/xfs_bmap.c` | `myxfs_bmap_*` — extent 分配/映射 |
| reflink/COW | `xfs_reflink.c` | `myxfs_reflink_*` — 写时复制 |

---

## 目录结构

```
myxfs/           内核模块源码
.aireports/      开发文档（dev_env, dev_plan, e2e_test_plan）
```

---

## 开发环境

- **编辑**: macOS（本机）
- **编译/测试**: UTM VM (CentOS Stream 9, SSH port 2222)
- **内核源码**: `~/Documents/MyGitHub/kernsrc/srpm_extracted/linux-5.14.0-710.el9/fs/xfs/`

详见 `.aireports/dev_env.md`。

---

## GitHub

https://github.com/paulforcoding/myxfs
