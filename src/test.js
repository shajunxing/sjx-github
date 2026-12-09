/*
在 https://github.com/settings/tokens 创建 classic token ，只需勾选 repo ，其它全不勾选。
*/
import("stdio", "stdlib", "os");
let token_file = "C:\\Users\\shajunxing\\Documents\\github-classic-personal-access-tokens.txt";
let curl_exe = "curl.exe"; // Windows 自带
let repo = "shajunxing/view-comic-here";
let local_home = "C:\\Users\\shajunxing\\Toolchain\\projects\\view-comic-here";
let fp = fopen(token_file, "r");
let token = fread(fp);
fclose(fp);
// 当前默认 api 版本是 2022-11-28 https://docs.github.com/en/rest/about-the-rest-api/api-versions
let curl_args = sprintf("-sS -H \"Accept: application/vnd.github+json\" -H \"Authorization: Bearer %s\" https://api.github.com/repos/%s/git/trees/main?recursive=1", token, repo);
function popen(exe, args) {
    let eout = endpoint(ET_PIPE);
    let pid = spawn(exe, args, null, eout);
    let fp = getfp(eout);
    let out = fread(fp);
    fclose(fp);
    waitpid(pid);
    return out;
}
let resp = popen(curl_exe, curl_args);
function dir_line(path) {
    return sprintf("%s", path);
}
function file_line(path, size, sha) {
    return sprintf("%s:%.0f:%s", path, size, sha);
}
let remote_list = [];
for (let item of fromjson(resp).tree) {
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
        let path = dir == null ? base : [dir, base]::join("/");
        if (isdir) {
            local_list::push(dir_line(path));
            process_dir(path);
        } else {
            let size = stat(path).size;
            let sha = popen("gitblob.exe", path);
            local_list::push(file_line(path, size, sha));
        }
    }
    listdir(dir == null ? "." : dir, cb);
}
process_dir();
local_list::sort();
print("LOCAL LIST");
for (let line of local_list) {
    print(line);
}
print();
let mod_list = [];
/* 按路径排序后的字典序进行归并比较，类似归并排序（Merge）的合并阶段 */
let l_idx = 0, r_idx = 0;
while(l_idx < local_list::length() && r_idx < remote_list::length()) {
    let l_line = local_list[l_idx];
    let r_line = remote_list[r_idx];
    let l_fields = l_line::split(":");
    let r_fields = r_line::split(":");
    if (l_fields[0] < r_fields[0]) {
        mod_list::push(sprintf("%s:%s", "delete", r_line));
        r_idx++;
    } else if (l_fields[0] < r_fields[0]) {
        mod_list::push(sprintf("%s:%s", "add", l_line));
        l_idx++;
    } else if (l_fields::length() != r_fields::length()) { /* 同名文件变目录（或反之） */
        mod_list::push(sprintf("%s:%s", "delete", r_line));
        r_idx++;
        mod_list::push(sprintf("%s:%s", "add", l_line));
        l_idx++;
    } else {
        if (l_fields::length() > 1 && (l_fields[1] != r_fields[1] || l_fields[2] != r_fields[2])) {
            mod_list::push(sprintf("%s:%s", "modify", r_line)); /* 需要"当前"的sha */
        }
        r_idx++;
        l_idx++;
    }
}
while (r_idx < remote_list::length()) {
    let r_line = remote_list[r_idx];
    mod_list::push(sprintf("%s:%s", "delete", r_line));
    r_idx++;
}
while(l_idx < local_list::length()) {
    let l_line = local_list[l_idx];
    mod_list::push(sprintf("%s:%s", "add", l_line));
    l_idx++;
}
mod_list::sort();
print("MODIFICATION LIST");
for (let line of mod_list) {
    print(line);
}
print();
for (let m_line of mod_list) {
    let m_fields = m_line::split(":");
    if (m_fields[0] == "modify") {
        let path = m_fields[1];
        let content = popen("base64.exe", path);
        let curl_args = sprintf("-sS -X PUT -H \"Accept: application/vnd.github+json\" -H \"Content-Type: application/json\" -H \"Authorization: Bearer %s\" https://api.github.com/repos/%s/contents/%s -d \"{\"\"message\"\":\"\"Add files via upload\"\",\"\"branch\"\":\"\"main\"\",\"\"sha\"\":\"\"%s\"\",\"\"content\"\":\"\"%s\"\"}\"", token, repo, path, m_fields[3], content);
        print(curl_exe, curl_args);
        popen(curl_exe, curl_args)::print();
    }
}