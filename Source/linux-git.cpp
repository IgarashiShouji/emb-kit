/**
 * embkit (smon)
 *
 * @file    linux-git.cpp
 * @brief   ekit gitdiff back end of Linux and Raspberry Pi: the git command
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * git is started without a shell (fork, exec): the arguments are not parsed again.
 *   files    git diff --no-renames --name-only -z A B
 *   hunks    git diff --no-color --no-ext-diff --no-textconv --no-renames -U0 A B -- :(literal)PATH
 *   content  git cat-file blob A:PATH
 * The same results as libgit2 of the Windows build (no rename detection, no context lines).
 */

#include "gitdiff.hpp"
#include <cerrno>
#include <cstring>
#include <poll.h>
#include <regex>
#include <stdexcept>
#include <sys/wait.h>
#include <unistd.h>

namespace gitdiff
{

namespace
{

/* run git with the arguments: the exit status (127: git not found), its standard output and error */
int run_git(const std::vector<std::string> & args, std::string & out, std::string & err)
{
    out.clear();
    err.clear();
    int fd_out[2], fd_err[2];
    if(0 != pipe(fd_out)) { throw std::runtime_error(std::string("pipe: ") + std::strerror(errno)); }
    if(0 != pipe(fd_err))
    {
        close(fd_out[0]); close(fd_out[1]);
        throw std::runtime_error(std::string("pipe: ") + std::strerror(errno));
    }
    std::vector<char *> argv;
    argv.push_back(const_cast<char *>("git"));
    for(auto & arg : args) { argv.push_back(const_cast<char *>(arg.c_str())); }
    argv.push_back(nullptr);
    pid_t pid = fork();
    if(pid < 0)
    {
        close(fd_out[0]); close(fd_out[1]); close(fd_err[0]); close(fd_err[1]);
        throw std::runtime_error(std::string("fork: ") + std::strerror(errno));
    }
    if(0 == pid)
    {
        dup2(fd_out[1], 1);
        dup2(fd_err[1], 2);
        close(fd_out[0]); close(fd_out[1]); close(fd_err[0]); close(fd_err[1]);
        execvp("git", argv.data());
        _exit(127);
    }
    close(fd_out[1]);
    close(fd_err[1]);
    struct pollfd fds[2] = { { fd_out[0], POLLIN, 0 }, { fd_err[0], POLLIN, 0 } };
    std::string * dst[2] = { &out, &err };
    int open_fds = 2;
    char buff[64 * 1024];
    while(0 < open_fds)
    {
        if(poll(fds, 2, -1) < 0)
        {
            if(EINTR == errno) { continue; }
            break;
        }
        for(int idx = 0; idx < 2; idx ++)
        {
            if((fds[idx].fd < 0) || (0 == fds[idx].revents)) { continue; }
            ssize_t len = read(fds[idx].fd, buff, sizeof(buff));
            if(0 < len) { dst[idx]->append(buff, len); continue; }
            if((len < 0) && (EINTR == errno)) { continue; }
            close(fds[idx].fd);
            fds[idx].fd = -1;
            open_fds --;
        }
    }
    for(auto & fd : fds) { if(0 <= fd.fd) { close(fd.fd); } }
    int status = 0;
    while((waitpid(pid, &status, 0) < 0) && (EINTR == errno)) { }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
}

std::string first_line(const std::string & s)
{
    auto end = s.find('\n');
    return (std::string::npos == end) ? s : s.substr(0, end);
}

class GitCommand : public Repository
{
    std::string repo;
    std::string a, b;       /* tree hashes */
    std::string version;

    /* git -C REPO ARGS...: the output, or an exception with the message of git */
    std::string git(const std::vector<std::string> & args)
    {
        std::vector<std::string> all = { "-C", repo };
        all.insert(all.end(), args.begin(), args.end());
        std::string out, err;
        int status = run_git(all, out, err);
        if(0 != status) { throw std::runtime_error("git " + args[0] + ": " + first_line(err)); }
        return out;
    }
    std::string commit(const std::string & rev)
    {
        std::string out, err;
        if(0 != run_git({ "-C", repo, "rev-parse", "--verify", "--quiet", "--end-of-options", rev + "^{tree}" }, out, err))
        {
            if(!err.empty()) { throw std::runtime_error(first_line(err)); }
            throw std::runtime_error("not found: " + rev);
        }
        return first_line(out);
    }

public:
    GitCommand(const std::string & r, const std::string & rev_a, const std::string & rev_b) : repo(r)
    {
        std::string out, err;
        if(127 == run_git({ "--version" }, out, err)) { throw std::runtime_error("git command not found (install git)"); }
        version = first_line(out);
        a = commit(rev_a);
        b = commit(rev_b);
    }
    std::vector<std::string> files(void) override
    {
        auto out = git({ "-c", "core.quotepath=off", "diff", "--no-renames", "--name-only", "-z", a, b });
        std::vector<std::string> list;
        size_t pos = 0;
        while(pos < out.size())
        {
            auto end = out.find('\0', pos);
            if(std::string::npos == end) { end = out.size(); }
            if(pos < end) { list.push_back(out.substr(pos, end - pos)); }
            pos = end + 1;
        }
        return list;
    }
    std::vector<Hunk> hunks(const std::string & path) override
    {
        auto out = git({ "diff", "--no-color", "--no-ext-diff", "--no-textconv", "--no-renames", "-U0", a, b, "--", ":(literal)" + path });
        static const std::regex head(R"(^@@ -([0-9]+)(?:,([0-9]+))? \+([0-9]+)(?:,([0-9]+))? @@)");
        std::vector<Hunk> list;
        size_t pos = 0;
        while(pos < out.size())
        {
            auto end = out.find('\n', pos);
            if(std::string::npos == end) { end = out.size(); }
            if(0 == out.compare(pos, 3, "@@ "))
            {
                std::string line = out.substr(pos, end - pos);
                std::smatch m;
                if(std::regex_search(line, m, head))
                {
                    Hunk h;
                    h.a_start = std::stoi(m[1].str());
                    h.a_lines = m[2].matched ? std::stoi(m[2].str()) : 1;
                    h.b_start = std::stoi(m[3].str());
                    h.b_lines = m[4].matched ? std::stoi(m[4].str()) : 1;
                    h.head    = line;
                    list.push_back(h);
                }
            }
            pos = end + 1;
        }
        return list;
    }
    bool content(bool first, const std::string & path, std::string & data) override
    {
        std::string err;
        return (0 == run_git({ "-C", repo, "cat-file", "blob", (first ? a : b) + ":" + path }, data, err));
    }
    std::string backend(void) const override { return version; }
};

} /* namespace */

std::unique_ptr<Repository> Repository::open(const std::string & repo, const std::string & a, const std::string & b)
{
    return std::unique_ptr<Repository>(new GitCommand(repo, a, b));
}

std::string arg_to_utf8(const std::string & arg)
{
    return arg;
}

std::string backend_library(void)
{
    return "";      /* the git command */
}

} /* namespace gitdiff */
