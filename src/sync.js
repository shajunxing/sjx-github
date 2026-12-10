import("stdio", "stdlib", "os", "github");
function synchronize(token_file, cert_file, owner, repo, local_home) {
    mg_disable_log();
    function https_request(host, port, method, target, headers, body) {
        let header_map = {
            "Host": host,
            "User-Agent": "Mozilla/5.0",
            "Accept": "*/*",
            "Connection": "close"
        };
        for (let key in headers) {
            header_map[key] = headers[key];
        }
        let req_header_list = [];
        req_header_list:: push(sprintf("%s %s HTTP/1.1", method, target));
        for (let key in header_map) {
            req_header_list:: push(sprintf("%s: %s", key, header_map[key]));
        }
        print(req_header_list[0]);
        let req_message = [req_header_list:: join("\r\n"), body]:: join("\r\n\r\n");
        let tls = sconnect(host, port, cert_file);
        try {
            ssend(tls, req_message);
        } catch (err) {
            print(err);
        }
        let resp_message = srecv(tls);
        let resp_message_parts = resp_message:: split("\r\n\r\n");
        let resp_header_list = resp_message_parts[0]:: split("\r\n");
        print(resp_header_list[0]);
        print("\n");
        let fields = resp_header_list[0]:: match("^([^\\s]+)\\s+([^\\s]+)\\s+(.+)$");
        header_map = {};
        for (let i = 1; i < resp_header_list:: length(); i++) {
            let fields = resp_header_list[i]:: split(": ");
            header_map[fields[0]] = fields[1];
        }
        let status = tonumber(fields[2]);
        let reason = fields[3];
        if (status >= 400 && status < 600) {
            /* 注意切勿打印 token */
            print(body);
            print();
            print(resp_message_parts[1]);
            throw reason;
        }
        return {
            status: status,
            reason: reason,
            headers: header_map,
            body: resp_message_parts[1]
        };
    }
    function github_api(method, path, body) {
        let fp = fopen(token_file, "r");
        let token = fread(fp);
        fclose(fp);
        let headers = {
            "Authorization": sprintf("Bearer %s", token),
            "Accept": "application/vnd.github+json",
            "X-GitHub-Api-Version": "2026-03-10"
        };
        if (body == null) {
            body = "";
        } else {
            if (typeof body != "string") body = body:: tojson();
            headers["Content-Type"] = "application/json";
            headers["Content-Length"] = body:: length():: tostring();
        }
        let target = sprintf("/repos/%s/%s/%s", owner, repo, path);
        let response = https_request("api.github.com", 443, method, target, headers, body);
        return response.body:: fromjson();
    }
    /**第二步：获取当前 Commit 和 Tree */
    let old_commit_sha = github_api("GET", "git/ref/heads/main").object.sha;
    let old_tree_sha = github_api("GET", sprintf("git/commits/%s", old_commit_sha)).tree.sha;
    function dir_line(path) {
        return sprintf("%s", path);
    }
    function file_line(path, size, sha) {
        return sprintf("%s:%.0f:%s", path, size, sha);
    }
    let remote_list = [];
    for (let item of github_api("GET", sprintf("git/trees/%s?recursive=1", old_tree_sha)).tree) {
        if (item.type == "tree") {
            push(remote_list, dir_line(item.path));
        } else if (item.type == "blob") {
            push(remote_list, file_line(item.path, item.size, item.sha));
        }
    }
    sort(remote_list);
    print("REMOTE LIST");
    for (let line of remote_list) {
        print(line);
    }
    print();
    chdir(local_home);
    let local_list = [];
    function process_dir(dir) {
        function cb(base, isdir) {
            let path = dir == null ? base : [dir, base]:: join("/");
            if (isdir) {
                local_list:: push(dir_line(path));
                process_dir(path);
            } else {
                let size = stat(path).size;
                local_list:: push(file_line(path, size, sha(path)));
            }
        }
        listdir(dir == null ? "." : dir, cb);
    }
    process_dir();
    local_list:: sort();
    print("LOCAL LIST");
    for (let line of local_list) {
        print(line);
    }
    print();
    let verb_add = "add", verb_chg = "chg", verb_del = "del";
    let mod_list = [];
    /* 按路径排序后的字典序进行归并比较，类似归并排序（Merge）的合并阶段 */
    let l_idx = 0, r_idx = 0;
    while (l_idx < local_list:: length() && r_idx < remote_list:: length()) {
        let l_line = local_list[l_idx];
        let r_line = remote_list[r_idx];
        let l_fields = l_line:: split(":");
        let r_fields = r_line:: split(":");
        if (l_fields[0] > r_fields[0]) {
            mod_list:: push(sprintf("%s:%s", verb_del, r_line));
            r_idx++;
        } else if (l_fields[0] < r_fields[0]) {
            mod_list:: push(sprintf("%s:%s", verb_add, l_line));
            l_idx++;
        } else if (l_fields:: length() != r_fields:: length()) { /* 同名文件变目录（或反之） */
            mod_list:: push(sprintf("%s:%s", verb_del, r_line));
            r_idx++;
            mod_list:: push(sprintf("%s:%s", verb_add, l_line));
            l_idx++;
        } else {
            if (l_fields:: length() > 1 && (l_fields[1] != r_fields[1] || l_fields[2] != r_fields[2])) {
                mod_list:: push(sprintf("%s:%s", verb_chg, r_line)); /* 需要"当前"的sha */
            }
            r_idx++;
            l_idx++;
        }
    }
    while (r_idx < remote_list:: length()) {
        let r_line = remote_list[r_idx];
        mod_list:: push(sprintf("%s:%s", verb_del, r_line));
        r_idx++;
    }
    while (l_idx < local_list:: length()) {
        let l_line = local_list[l_idx];
        mod_list:: push(sprintf("%s:%s", verb_add, l_line));
        l_idx++;
    }
    mod_list:: sort();
    print("MODIFICATION LIST");
    for (let m_line of mod_list) {
        print(m_line);
    }
    print();
    /**第三步：上传新增和修改文件的内容 */
    let new_tree = [];
    try { /* 把正确的提交掉，避免重复上传 */
        for (let m_line of mod_list) {
            let m_fields = m_line:: split(":");
            if (m_fields:: length() == 2) continue; /* 忽略目录 */
            if (m_fields[0] == verb_add || m_fields[0] == verb_chg) {
                print(m_fields[1]);
                let body = { "content": base64(m_fields[1]), "encoding": "base64" };
                new_tree:: push({
                    "path": m_fields[1],
                    "mode": "100644",
                    "type": "blob",
                    "sha": github_api("POST", "git/blobs", body).sha
                });
            } else {
                new_tree:: push({
                    "path": m_fields[1],
                    "mode": "100644",
                    "type": "blob",
                    "sha": "FUCKYOUIDIOT" /* 删除要求json字符串里保留 null ，所以此处占位再字符串替换 */
                });
            }
        }
    } catch (err) {
        print(err);
    }
    if (new_tree:: length() == 0) {
        print("Nothing to be done");
        print("\n\n\n\n");
        return;
    }
    /**第四步：一次性创建新的 Tree */
    let body = { "base_tree": old_tree_sha, "tree": new_tree }:: tojson():: replace("\"FUCKYOUIDIOT\"", "null");
    let new_tree_sha = github_api("POST", "git/trees", body).sha;
    if (new_tree_sha == null) return;
    /**第五步：创建一个 Commit */
    body = { "message": "Add files via upload", "tree": new_tree_sha, "parents": [old_commit_sha] };
    let new_commit_sha = github_api("POST", "git/commits", body).sha;
    if (new_commit_sha == null) return;
    /**第六步：更新 main 分支 */
    body = { "sha": new_commit_sha, "force": false };
    github_api("PATCH", "git/refs/heads/main", body);
    print("\n\n\n\n");
}
let token_file = "C:\\Users\\shajunxing\\Documents\\github-classic-personal-access-tokens.txt";
let cert_file = realpath(joinpath(splitpath(argv[0])[0], "cacert.pem"));
let owner = "shajunxing";
let projects = [
    ["banana-preference", "D:\\Blizzard Entertainment\\World of Warcraft\\_retail_\\Interface\\AddOns\\BananaPreference"],
    ["banana-preference-vanilla", "C:\\Users\\shajunxing\\World of Warcraft 1.12.1.5875 enUS\\Interface\\AddOns\\BananaPreference"],
    ["banana-preference-wrath", "C:\\Users\\shajunxing\\World of Warcraft 3.3.5a.12340\\Interface\\AddOns\\BananaPreference"],
    ["linux-purification-plan", "C:\\Users\\shajunxing\\Toolchain\\projects\\linux-purification-plan"],
    ["sjx-abc", "C:\\Users\\shajunxing\\Toolchain\\projects\\sjx-abc"],
    ["sjx-github", "C:\\Users\\shajunxing\\Toolchain\\projects\\sjx-github"],
    ["sjx-make", "C:\\Users\\shajunxing\\Toolchain\\projects\\sjx-make"],
    ["sjx-script", "C:\\Users\\shajunxing\\Toolchain\\projects\\sjx-script"],
    ["sjx-utils", "C:\\Users\\shajunxing\\Toolchain\\projects\\sjx-utils"],
    ["view-comic-here", "C:\\Users\\shajunxing\\Toolchain\\projects\\view-comic-here"]
];
for (let proj of projects) {
    synchronize(token_file, cert_file, owner, proj[0], proj[1]);
}
