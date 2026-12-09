我讨厌 git 那些繁琐的概念（本地仓库、 .git 隐藏目录...），我特么只需要同步功能，所以我花了几天时间撸了这个同步工具。

没有任何 git 功能，只有纯粹的同步，把本地文件夹同步到 github 项目。我请 chatgpt 帮我搜过类似项目，都没有我功能完整，大部分只能新增修改，却没有删除。

项目依赖我自己的脚本语言 <https://github.com/shajunxing/sjx-script> 和我自己的构建系统 <https://github.com/shajunxing/sjx-make> ，把它们的 bin 目录添加到 PATH 环境变量里，然后打开 src/sync.js ，代码非常简单易懂，拉到最下面，把 token 文件改成你自己的，也就是在这里 <https://github.com/settings/tokens> 创建的（创建classic的勾选repo即可）保存进文本文件里。那个 cacert.pem 是 tls 连接的根证书，可以在 <https://curl.se/ca/cacert.pem> 下载最新版。所有者和项目列表改成你自己的。最后执行 js sync.js 即可。

