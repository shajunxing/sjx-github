# 你给我举个具体的例子吧，比如我的项目地址是 <https://github.com/shajunxing/view-comic-here>，举个具体的：新增一个文件、删除一个文件、修改一个文件、新增一个目录、删除一个目录，用Database API 一步步怎么做

可以。我们就用你的真实仓库做例子：

**仓库：** [shajunxing/view-comic-here](https://github.com/shajunxing/view-comic-here?utm_source=chatgpt.com)

我查了一下，目前默认分支是 `main`，根目录有 `bin/`、`LICENSE`、`README.md`、`env.bat`、`screenshot.png` 等文件。

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub



假设这次同步要完成以下五件事：

| 操作   | 路径                             |
| ---- | ------------------------------ |
| 新增文件 | `sync-demo.txt`                |
| 修改文件 | `README.md`                    |
| 删除文件 | `screenshot.png`               |
| 新增目录 | `examples/`，里面放 `hello.txt`    |
| 删除目录 | `old-dir/`，里面有 `a.txt`、`b.txt` |

这里的 `old-dir/` 是演示用的目录名，你实际使用时替换成仓库中确实存在的目录及其文件。为了避免误删，我不直接拿你现有的 `bin/` 做删除示范。

下面全部使用 Windows `cmd.exe` 的命令格式。

## **第一步：准备变量**

```
set GH_TOKEN=你的GitHub_TOKEN
set OWNER=shajunxing
set REPO=view-comic-here
set BRANCH=main
```

Token 需要具有该仓库的 `Contents: Read and write` 权限。

## **第二步：获取当前 Commit 和 Tree**

先获取当前分支指向的 Commit：

```
curl -sS ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  -H "X-GitHub-Api-Version: 2026-03-10" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/ref/heads/%BRANCH%
```

返回 JSON 中找到：

```
{
  "object": {
    "sha": "OLD_COMMIT_SHA"
  }
}
```

再获取这个 Commit：

```
curl -sS ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  -H "X-GitHub-Api-Version: 2026-03-10" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/commits/OLD_COMMIT_SHA
```

找到：

```
{
  "tree": {
    "sha": "OLD_TREE_SHA"
  }
}
```

现在有两个重要值：

- `OLD_COMMIT_SHA`：当前 Commit。
- `OLD_TREE_SHA`：当前文件目录树。

后面创建新 Tree 时要用 `OLD_TREE_SHA`，创建 Commit 时要用 `OLD_COMMIT_SHA`。

## **第三步：上传新增和修改文件的内容**

这里需要创建三个 Blob：

1. `sync-demo.txt`
2. 修改后的 `README.md`
3. `examples/hello.txt`

注意：**删除文件不需要上传 Blob。**

### **3.1 新增 sync-demo.txt**

假设文件内容是：

```
This is a new file.
```

Base64：

```
VGhpcyBpcyBhIG5ldyBmaWxlLgo=
```

执行：

```
curl -sS -X POST ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  -H "Content-Type: application/json" ^
  -H "X-GitHub-Api-Version: 2026-03-10" ^
  -d "{\"content\":\"VGhpcyBpcyBhIG5ldyBmaWxlLgo=\",\"encoding\":\"base64\"}" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/blobs
```

返回：

```
{
  "sha": "NEW_FILE_BLOB_SHA"
}
```

记下这个 SHA。

### **3.2 修改 README.md**

假设你已经在本地修改了 README.md，并且使用之前写的 C 程序生成了它的 Base64 内容。

执行：

```
curl -sS -X POST ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  -H "Content-Type: application/json" ^
  -H "X-GitHub-Api-Version: 2026-03-10" ^
  -d "{\"content\":\"README修改后的完整Base64内容\",\"encoding\":\"base64\"}" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/blobs
```

这里的内容必须是**修改后整个 README.md 文件的完整内容**，而不是仅仅上传修改部分。

记下返回的 `MODIFIED_README_BLOB_SHA`。

### **3.3 新增 examples/hello.txt**

假设文件内容：

```
Hello from examples.
```

Base64：

```
SGVsbG8gZnJvbSBleGFtcGxlcy4K
```

执行：

```
curl -sS -X POST ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  -H "Content-Type: application/json" ^
  -H "X-GitHub-Api-Version: 2026-03-10" ^
  -d "{\"content\":\"SGVsbG8gZnJvbSBleGFtcGxlcy4K\",\"encoding\":\"base64\"}" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/blobs
```

记下返回的 `EXAMPLE_BLOB_SHA`。

到这里，三个 Blob 都已经上传到 GitHub 的对象数据库，但**仓库分支还没有发生任何变化，也没有产生 Commit**。

[image](https://www.google.com/s2/favicons?domain=https://docs.github.com\&sz=32)

GitHub Docs+1



## **第四步：一次性创建新的 Tree**

这是最关键的一步。

将五种操作全部放进同一个请求：

```
curl -sS -X POST ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  -H "Content-Type: application/json" ^
  -H "X-GitHub-Api-Version: 2026-03-10" ^
  -d "{\"base_tree\":\"OLD_TREE_SHA\",\"tree\":[{\"path\":\"sync-demo.txt\",\"mode\":\"100644\",\"type\":\"blob\",\"sha\":\"NEW_FILE_BLOB_SHA\"},{\"path\":\"README.md\",\"mode\":\"100644\",\"type\":\"blob\",\"sha\":\"MODIFIED_README_BLOB_SHA\"},{\"path\":\"examples/hello.txt\",\"mode\":\"100644\",\"type\":\"blob\",\"sha\":\"EXAMPLE_BLOB_SHA\"},{\"path\":\"screenshot.png\",\"mode\":\"100644\",\"type\":\"blob\",\"sha\":null},{\"path\":\"old-dir/a.txt\",\"mode\":\"100644\",\"type\":\"blob\",\"sha\":null},{\"path\":\"old-dir/b.txt\",\"mode\":\"100644\",\"type\":\"blob\",\"sha\":null}]}" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/trees
```

注意把里面的 SHA 占位符换成第三步和第二步得到的真实 SHA。

这个请求一次性表达了：

| 路径                   | 操作 | Tree 中的表达   |
| -------------------- | -- | ----------- |
| `sync-demo.txt`      | 新增 | 新 Blob SHA  |
| `README.md`          | 修改 | 新 Blob SHA  |
| `examples/hello.txt` | 新增 | 新 Blob SHA  |
| `screenshot.png`     | 删除 | `sha: null` |
| `old-dir/a.txt`      | 删除 | `sha: null` |
| `old-dir/b.txt`      | 删除 | `sha: null` |

这里有两个关键点：

**新增目录：** Git 不保存独立的空目录。只要增加 `examples/hello.txt`，`examples/` 就自然出现。

**删除目录：** 需要把目录下所有被 Git 跟踪的文件逐一删除。不能只删除一个目录名。假如目录里有 100 个文件，就在 `tree` 数组里放 100 个删除项。

如果你不知道目录里有哪些文件，可以先请求当前 Tree：

```
curl -sS ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/trees/OLD_TREE_SHA?recursive=1
```

然后找出所有以 `old-dir/` 开头的文件路径。删除项中的 `mode`、`type` 可以沿用原 Tree 对应文件的值。

成功后返回：

```
{
  "sha": "NEW_TREE_SHA"
}
```

记下这个 SHA。

[image](https://www.google.com/s2/favicons?domain=https://docs.github.com\&sz=32)

GitHub Docs



## **第五步：创建一个 Commit**

现在所有修改已经汇总到一个 Tree，只需要创建一个 Commit：

```
curl -sS -X POST ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  -H "Content-Type: application/json" ^
  -H "X-GitHub-Api-Version: 2026-03-10" ^
  -d "{\"message\":\"Sync local directory\",\"tree\":\"NEW_TREE_SHA\",\"parents\":[\"OLD_COMMIT_SHA\"]}" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/commits
```

返回：

```
{
  "sha": "NEW_COMMIT_SHA"
}
```

注意这里：

- `tree` 是刚才创建的新 Tree SHA。
- `parents` 是原来的 Commit SHA。

这样就创建了一个包含全部变更的 Commit。

[image](https://www.google.com/s2/favicons?domain=https://docs.github.com\&sz=32)

GitHub Docs



## **第六步：更新 main 分支**

最后把 `main` 指向刚才的新 Commit：

```
curl -sS -X PATCH ^
  -H "Authorization: Bearer %GH_TOKEN%" ^
  -H "Accept: application/vnd.github+json" ^
  -H "Content-Type: application/json" ^
  -H "X-GitHub-Api-Version: 2026-03-10" ^
  -d "{\"sha\":\"NEW_COMMIT_SHA\",\"force\":false}" ^
  https://api.github.com/repos/%OWNER%/%REPO%/git/refs/heads/%BRANCH%
```

成功返回 HTTP `200`，分支更新完成。`force:false` 可以避免覆盖其他人刚刚推送的新提交。若返回冲突，需要重新获取最新分支状态，再重新构建 Tree 和 Commit。

[image](https://www.google.com/s2/favicons?domain=https://docs.github.com\&sz=32)

GitHub Docs



## **最终总结**

## **本次同步的请求数量**

获取 Ref 和 Commit

**2 次**

创建 3 个 Blob

**3 次**

创建 Tree

**1 次**

创建 Commit

**1 次**

更新 Ref

**1 次**

**总计**

# **8 次**

如果已有当前 Commit 和 Tree SHA，则本次实际提交阶段只需要 6 次请求。Blob 请求可以并行执行。

对你的同步程序而言，核心就是：

**先上传所有新增和修改文件的 Blob，再用一次 Tree 请求统一描述所有新增、修改、删除，最后创建一个 Commit 并更新分支。**

另外，GitHub Tree API 还允许直接在 Tree 条目中使用 `content` 提交文本内容，不一定每个文本文件都必须单独创建 Blob；但对于你的二进制文件，单独使用 Blob API 和 Base64 更直接。

[image](https://www.google.com/s2/favicons?domain=https://docs.github.com\&sz=32)

GitHub Docs+1
