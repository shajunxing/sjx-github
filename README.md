# sjx-github

一个简单、轻量的 GitHub 文件夹同步工具。

我不喜欢 Git 那些繁琐的概念，例如本地仓库、`.git` 隐藏目录、暂存区、分支管理等。很多时候，我只想把一个本地文件夹同步到 GitHub，没必要为此引入一整套 Git 工作流。

所以，我写了这个工具。

**它不提供 Git 功能，只专注于文件同步。**

## 功能

- 将本地文件夹同步到 GitHub 仓库。
- 自动比较本地文件与远程文件。
- 支持新增、修改和删除文件。
- 不需要创建本地 Git 仓库，也不需要 `.git` 目录。
- 直接通过 GitHub API 操作远程仓库。

同步时，以本地文件夹为准：本地新增或修改的文件会更新到 GitHub，本地不存在的远程文件会被删除。

## 依赖

本项目使用我自己的脚本语言 [SJX Script](https://github.com/shajunxing/sjx-script) 编写，并使用自己的构建系统 [SJX Make](https://github.com/shajunxing/sjx-make)。

使用前，请先下载这两个项目，并将它们各自的 `bin` 目录添加到系统的 `PATH` 环境变量中。

## 使用方法

### 1. 配置 GitHub Token

前往 [GitHub Personal Access Tokens](https://github.com/settings/tokens) 创建一个 **Personal access token (classic)**，勾选 `repo` 权限即可。

将生成的 Token 保存到一个文本文件中，然后在 `src/sync.js` 中修改 Token 文件路径。

**注意：请妥善保管 Token，不要将它提交到公开仓库。**

### 2. 配置 TLS 根证书

项目使用 `cacert.pem` 验证 HTTPS 服务器证书。

可以从 curl 官方网站下载最新版根证书：

<https://curl.se/ca/cacert.pem>

将下载的文件放到程序能够找到的位置，并按实际路径配置。

### 3. 配置同步项目

打开 `src/sync.js`，修改其中的仓库所有者、仓库名称以及本地文件夹路径等配置，使其对应你自己的 GitHub 仓库和本地目录。

### 4. 开始同步

在终端中进入 `src` 目录，执行：

```sh
js sync.js
```

程序会自动比较本地文件夹与 GitHub 仓库，并完成同步。

# sjx-github

A simple and lightweight tool for syncing local folders with GitHub repositories.

I don't like the complexity of Git concepts such as local repositories, hidden `.git` directories, staging areas, and branch management. Often, all I want is to sync a local folder with GitHub. There is no need to introduce an entire Git workflow just for that.

That's why I created this tool.

**It doesn't implement Git functionality. It focuses solely on file synchronization.**

## Features

- Sync local folders with GitHub repositories.
- Automatically compare local and remote files.
- Support adding, modifying, and deleting files.
- No need to create a local Git repository or a `.git` directory.
- Interact directly with remote repositories through the GitHub API.

The local folder is treated as the source of truth during synchronization: new and modified local files are uploaded to GitHub, while remote files that no longer exist locally are deleted.

## Dependencies

This project is written in my own scripting language, [SJX Script](https://github.com/shajunxing/sjx-script), and uses my own build system, [SJX Make](https://github.com/shajunxing/sjx-make).

Before using the project, download both and add their respective `bin` directories to your system's `PATH` environment variable.

## Usage

### 1. Configure a GitHub Token

Visit [GitHub Personal Access Tokens](https://github.com/settings/tokens) and create a **Personal access token (classic)** with the `repo` permission.

Save the generated token in a text file, then update the token file path in `src/sync.js`.

**Note: Keep your token private. Never commit it to a public repository.**

### 2. Configure the TLS Root Certificate

The project uses `cacert.pem` to verify HTTPS server certificates.

You can download the latest CA certificate bundle from the official curl website:

<https://curl.se/ca/cacert.pem>

Place the downloaded file somewhere accessible to the program and configure its path accordingly.

### 3. Configure the Sync Target

Open `src/sync.js` and update the configuration, including the repository owner, repository name, and local folder path, to match your GitHub repository and local directory.

### 4. Run the Synchronization

Open a terminal in the `src` directory and run:

```sh
js sync.js
```

The program will automatically compare the local folder with the GitHub repository and synchronize the changes.