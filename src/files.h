// File name order and folder searching for everything except Windows.
#pragma once
static bool earlier(const wstring &a, const wstring &b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (iswdigit(a[i]) && iswdigit(b[j])) {
            while (i < a.size() && a[i] == '0') i++; while (j < b.size() && b[j] == '0') j++;
            size_t p = i, q = j; while (p < a.size() && iswdigit(a[p])) p++; while (q < b.size() && iswdigit(b[q])) q++;
            if (p - i != q - j) return p - i < q - j; int c = a.compare(i, p - i, b, j, q - j); if (c) return c < 0; i = p; j = q; continue;
        }
        wint_t x = towlower(a[i]), y = towlower(b[j]); if (x != y) return x < y; i++; j++;
    }
    if (a.size() - i != b.size() - j) return a.size() - i < b.size() - j; return a < b;
}
static void walk(const string &p, vector<wstring> &out, int depth = 0) {
    struct stat s; if ((depth ? lstat(p.c_str(), &s) : stat(p.c_str(), &s))) return;
    if (S_ISREG(s.st_mode) || (depth && S_ISLNK(s.st_mode) && !stat(p.c_str(), &s) && S_ISREG(s.st_mode))) { out.push_back(fromUtf8(p)); return; }
    if (!S_ISDIR(s.st_mode) || depth > 12) return; DIR *d = opendir(p.c_str()); if (!d) return;
    while (dirent *e = readdir(d)) if (e->d_name[0] != '.') walk(p + (p.back() == '/' ? "" : "/") + e->d_name, out, depth + 1);
    closedir(d);
}
