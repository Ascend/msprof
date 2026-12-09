# msProf安装指南

本文档介绍msProf工具的安装方法，给出在线安装、离线安装和源码安装三种方式，并说明安装验证、卸载与升级操作，适用于需要安装msProf工具的开发者。

## 1. 安装说明

本工具已集成于CANN中，若已安装CANN且无需更新此工具，可直接使用，无需按本文档安装。

若您的环境尚未安装CANN，请参见《[CANN 快速安装](https://www.hiascend.com/zh/cann/download)》安装昇腾NPU驱动和CANN软件（包含Toolkit和ops包），并配置环境变量。

如需单独升级本工具或使用最新版本，您可通过以下三种方式进行安装：[在线安装](#21-在线安装)、[离线安装](#22-离线安装)、[源码安装](#23-源码安装)。

## 2. 安装方式

### 2.1 在线安装

若您的设备具备互联网访问能力，可通过一条命令自动完成工具的下载与安装。请参见昇腾社区MindStudio[下载](https://www.hiascend.com/zh/developer/software/mindstudio/download)页面，选择对应的CANN版本，并在安装方式中选择“在线安装”，系统将引导您完成后续操作。

### 2.2 离线安装

对处于企业内网等无外网环境的设备，请先在可联网的机器上下载完整的离线安装包，再将其传输至目标设备进行安装。请参见昇腾社区MindStudio[下载](https://www.hiascend.com/zh/developer/software/mindstudio/download)页面，选择对应的CANN版本，并在安装方式中选择“离线安装”，获取对应的安装包及操作指引。

### 2.3 源码安装

如需使用最新代码的功能，或对源码进行修改以增强功能，可下载本仓库代码，自行编译、打包工具并完成安装。

#### 2.3.1 环境准备

源码编译统一使用MindStudio标准构建环境。

- 日常开发或使用已发布镜像，请参考《[MindStudio工具开发环境安装指导](https://gitcode.com/Ascend/msot/blob/master/docs/zh/common/dev_env_setup.md)》。
- 需要从基础操作系统复现环境、执行源码构建验证或单元测试验证时，必须参考《[MindStudio统一构建镜像制作指南](https://gitcode.com/Ascend/msot/blob/master/docs/zh/common/docker_image_build_guide.md)》，从openEuler基础镜像现场构建环境镜像。

本文档后续的源码编译和单元测试命令，均在上述指定镜像容器或现场构建的环境镜像的容器中执行，CANN软件包版本、GCC版本和Python版本以统一镜像制作指南为准，本仓库不重复维护。

镜像构建完成后，必须使用统一镜像制作指南第7章给出的 `ctr_in.py` 命令，在交互式终端中启动并进入容器。不得使用普通 `docker run` 创建容器，也不得使用 `docker exec <容器名> bash -c '<命令>'` 替代交互式环境；否则可能跳过 Python、GCC 和 CANN 环境初始化。

进入 `ctr_in.py` 打开的交互式容器Shell后，执行如下命令克隆本仓库：

```bash
cd ~
git clone https://gitcode.com/Ascend/msprof.git -b master
```

#### 2.3.2 执行编译

保持在 `ctr_in.py` 打开的同一个交互式容器Shell中，在仓库根目录执行以下命令，自动完成依赖下载与构建：

```bash
cd ~/msprof
python3 build.py
```

构建成功后，安装包将生成在 `artifacts/` 目录下。

#### 2.3.3 执行单元测试（可选）

此步骤非安装必需。如需验证代码基本功能，可执行单元测试：

```bash
cd ~/msprof
python3 build.py test
```

命令返回码为0，且测试用例均无失败，表示单元测试通过。

#### 2.3.4 安装run包

同时生成的whl包会打入run包中，直接安装run包即可：

1. 执行以下命令为run包添加可执行权限：

   ```bash
   cd ~/msprof/artifacts
   chmod +x mindstudio-profiler_{version}_{arch}.run
   ```

2. 执行安装命令。

   ```bash
   ./mindstudio-profiler_{version}_{arch}.run --install
   ```

   安装命令支持`--install-path`等参数，具体请参见[安装run包参数说明](#61-安装run包参数说明)。

   安装完成后，若显示如下信息，则说明软件安装成功。

   ```text
   mindstudio-profiler package install success.
   ```

## 3. 验证安装

安装完成后，执行以下命令验证工具是否安装成功：

```bash
msprof --help
```

若输出不报错，且能显示帮助信息，则表明安装成功。

若 `msprof --help` 提示命令不存在，请确认当前终端使用的是安装 `msprof` 的Python环境。

## 4. 卸载

可通过如下步骤卸载：

1. 下载脚本。

   ```bash
   curl -O https://inst.obs.cn-north-4.myhuaweicloud.com/26.1.0/ms_install.py
   ```

   > [!NOTE]
   >
   > - 需要联网环境才能下载，若环境不允许联网或离线，请先在可联网的环境下载该脚本后拷贝到目标设备。
   > - 若执行命令无响应或出现连接失败、SSL证书错误等问题，请参见[FAQ](https://www.hiascend.com/developer/blog/details/02176213671719317003)。

2. 执行卸载。

   ```bash
   python ms_install.py uninstall {tools_name}
   ```

   其中{tools_name}配置为需卸载的工具名称，可通过`python ms_install.py help`命令查询，在打印信息中的Available Tools字段下显示工具名称。

   卸载成功打印如下信息：

   ```text
   Successfully uninstalled 1 tool ({tools_name})
   ```

## 5. 升级

升级即“先卸后装”。直接执行安装命令，工具将自动卸载旧版本，并引导您完成覆盖安装。

msProf工具集成于CANN中，升级版本时需要关注MindStudio与CANN的版本配套关系，请参见《[版本说明](https://gitcode.com/Ascend/release-management/blob/master/MindStudio/master/release_notes.md)》。

## 6. 附录

### 6.1 安装run包参数说明

msProf工具run包的安装命令可配置如下参数。

| 参数              | 可选/必选 | 说明                                                         |
| ----------------- | --------- | ------------------------------------------------------------ |
| --install         | 可选      | 安装软件包，安装路径请参见--install-path参数说明。           |
| --uninstall       | 可选      | 卸载软件包，卸载路径请参见--install-path参数说明。           |
| --install-path    | 可选      | 安装、卸载路径，必须指定到CANN安装目录，例如：`/usr/local/Ascend/cann-9.0.0`。<br/>未配置本参数时：<br/>&#8226; 优先使用环境变量`ASCEND_HOME_PATH`指向的CANN目录，须先使能CANN环境变量。<br/>&#8226; 未设置`ASCEND_HOME_PATH`环境变量时，默认安装、卸载路径为：`${HOME}/Ascend/cann`。root用户时，`${HOME}`为`/usr/local`；非root用户时，`${HOME}`为当前用户的家目录。 |
| --install-for-all | 可选      | 安装时，允许其他用户具有安装用户组的权限。当安装携带该参数时，支持其他用户使用msProf运行业务，但该参数存在安全风险，请谨慎使用。 |
| --help            | 可选      | 查看帮助信息。                                               |
