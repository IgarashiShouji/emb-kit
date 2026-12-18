/**
 * embkit (smon)
 *
 * @file    mingw-git.cpp
 * @brief   ekit gitdiff back end of Windows: libgit2 in the binary
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * The git command is not needed (it may not be in PATH where a batch file runs).
 * libgit2 is built without network (no HTTPS, no SSH): it only reads the repository.
 * The same results as the git command of the Linux build (no rename detection, no context lines).
 */

#include "gitdiff.hpp"
#include <git2.h>
#include <stdexcept>
#include <windows.h>
#include <shellapi.h>

namespace gitdiff
{

namespace
{

std::string last_error(const std::string & what)
{
    const git_error * err = git_error_last();
    return what + ": " + (((nullptr != err) && (nullptr != err->message)) ? err->message : "error");
}

class LibGit2 : public Repository
{
    git_repository * repo   = nullptr;
    git_tree *       tree_a = nullptr;
    git_tree *       tree_b = nullptr;

    git_tree * tree_of(const std::string & rev)
    {
        git_object * obj = nullptr;
        if(0 != git_revparse_single(&obj, repo, rev.c_str())) { throw std::runtime_error(last_error("not found: " + rev)); }
        git_object * peeled = nullptr;
        int ret = git_object_peel(&peeled, obj, GIT_OBJECT_TREE);
        git_object_free(obj);
        if(0 != ret) { throw std::runtime_error(last_error("not a commit: " + rev)); }
        return reinterpret_cast<git_tree *>(peeled);
    }
    void close(void)
    {
        if(nullptr != tree_a) { git_tree_free(tree_a); tree_a = nullptr; }
        if(nullptr != tree_b) { git_tree_free(tree_b); tree_b = nullptr; }
        if(nullptr != repo)   { git_repository_free(repo); repo = nullptr; }
    }
    /* the diff of the two trees: no rename detection, no context lines */
    git_diff * diff(const std::string * path)
    {
        git_diff_options opts = GIT_DIFF_OPTIONS_INIT;
        opts.context_lines = 0;
        char * paths[1];
        if(nullptr != path)
        {
            paths[0] = const_cast<char *>(path->c_str());
            opts.pathspec.strings = paths;
            opts.pathspec.count   = 1;
            opts.flags |= GIT_DIFF_DISABLE_PATHSPEC_MATCH;     /* the path itself, not a pattern */
        }
        git_diff * d = nullptr;
        if(0 != git_diff_tree_to_tree(&d, repo, tree_a, tree_b, &opts)) { throw std::runtime_error(last_error("diff")); }
        return d;
    }

public:
    LibGit2(const std::string & path, const std::string & a, const std::string & b)
    {
        git_libgit2_init();
        try
        {
            if(0 != git_repository_open_ext(&repo, path.c_str(), 0, nullptr)) { throw std::runtime_error(last_error("repository " + path)); }
            tree_a = tree_of(a);
            tree_b = tree_of(b);
        }
        catch(...)
        {
            close();
            git_libgit2_shutdown();
            throw;
        }
    }
    ~LibGit2(void) override
    {
        close();
        git_libgit2_shutdown();
    }
    std::vector<std::string> files(void) override
    {
        std::vector<std::string> list;
        git_diff * d = diff(nullptr);
        size_t count = git_diff_num_deltas(d);
        for(size_t idx = 0; idx < count; idx ++)
        {
            const git_diff_delta * delta = git_diff_get_delta(d, idx);
            if(GIT_DELTA_UNMODIFIED == delta->status) { continue; }
            list.push_back(delta->new_file.path);
        }
        git_diff_free(d);
        return list;
    }
    std::vector<Hunk> hunks(const std::string & path) override
    {
        std::vector<Hunk> list;
        git_diff * d = diff(&path);
        auto hunk_cb = [](const git_diff_delta *, const git_diff_hunk * hunk, void * payload) -> int
        {
            std::string head(hunk->header, hunk->header_len);
            while(!head.empty() && (('\n' == head.back()) || ('\r' == head.back()))) { head.pop_back(); }
            static_cast<std::vector<Hunk> *>(payload)->push_back({ hunk->old_start, hunk->old_lines, hunk->new_start, hunk->new_lines, head });
            return 0;
        };
        git_diff_foreach(d, nullptr, nullptr, hunk_cb, nullptr, &list);
        git_diff_free(d);
        return list;
    }
    bool content(bool first, const std::string & path, std::string & data) override
    {
        data.clear();
        git_tree_entry * entry = nullptr;
        if(0 != git_tree_entry_bypath(&entry, (first ? tree_a : tree_b), path.c_str())) { return false; }
        git_blob * blob = nullptr;
        int ret = git_blob_lookup(&blob, repo, git_tree_entry_id(entry));
        git_tree_entry_free(entry);
        if(0 != ret) { return false; }
        data.assign(static_cast<const char *>(git_blob_rawcontent(blob)), static_cast<size_t>(git_blob_rawsize(blob)));
        git_blob_free(blob);
        return true;
    }
    std::string backend(void) const override { return "libgit2 " LIBGIT2_VERSION; }
};

std::string narrow(const std::wstring & w, UINT cp)
{
    if(w.empty()) { return ""; }
    int len = WideCharToMultiByte(cp, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(len, '\0');
    WideCharToMultiByte(cp, 0, w.c_str(), static_cast<int>(w.size()), &s[0], len, nullptr, nullptr);
    return s;
}

std::wstring widen(const std::string & s, UINT cp)
{
    if(s.empty()) { return L""; }
    int len = MultiByteToWideChar(cp, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(len, L'\0');
    MultiByteToWideChar(cp, 0, s.c_str(), static_cast<int>(s.size()), &w[0], len);
    return w;
}

} /* namespace */

std::unique_ptr<Repository> Repository::open(const std::string & repo, const std::string & a, const std::string & b)
{
    return std::unique_ptr<Repository>(new LibGit2(repo, a, b));
}

std::string backend_library(void)
{
    return "    libgit2 Revision " LIBGIT2_VERSION "\n";
}

/*
 * argv of the C runtime is in the ANSI code page: a character that it does not have (e.g.
 * Chinese on Japanese Windows) is lost. The argument is taken again from the UTF-16 command
 * line: the argument (or the end of it, e.g. --title=TEXT) whose ANSI text is ARG.
 */
std::string arg_to_utf8(const std::string & arg)
{
    int argc = 0;
    LPWSTR * argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if(nullptr != argv)
    {
        for(int idx = 1; idx < argc; idx ++)
        {
            std::wstring w(argv[idx]);
            for(size_t pos = 0; pos < w.size(); pos ++)
            {
                auto tail = w.substr(pos);
                if(narrow(tail, CP_ACP) == arg)
                {
                    LocalFree(argv);
                    return narrow(tail, CP_UTF8);
                }
            }
        }
        LocalFree(argv);
    }
    return narrow(widen(arg, CP_ACP), CP_UTF8);
}

} /* namespace gitdiff */
