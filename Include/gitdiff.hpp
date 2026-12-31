/**
 * embkit (smon)
 *
 * @file    gitdiff.hpp
 * @brief   ekit gitdiff: the diff of two git revisions as SVG files (one for each file)
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * The repository is read by a back end of each platform:
 *   Linux, Raspberry Pi: the git command (linux-git.cpp)
 *   Windows:             libgit2 in the binary (mingw-git.cpp), no git command needed
 * The text, its encoding and the SVG are made in gitdiff.cpp for all of them.
 */

#ifndef __gitdiff_hpp__
#define __gitdiff_hpp__

#include <memory>
#include <string>
#include <vector>

namespace gitdiff
{

/* a changed part of a file (diff with no context lines) */
struct Hunk
{
    int         a_start, a_lines;   /* lines in revision A */
    int         b_start, b_lines;   /* lines in revision B */
    std::string head;               /* "@@ -a,n +b,m @@ text" without the new line */
};

/* the diff of two revisions in one repository */
class Repository
{
public:
    virtual ~Repository(void) { }
    /* the files that differ (the path in B, or in A if B does not have it) */
    virtual std::vector<std::string> files(void) = 0;
    /* the changed parts of one file */
    virtual std::vector<Hunk> hunks(const std::string & path) = 0;
    /* the content of the file in revision A (first) or B; false if the revision does not have it */
    virtual bool content(bool first, const std::string & path, std::string & data) = 0;
    /* the name of the back end, e.g. "libgit2 1.9.8" */
    virtual std::string backend(void) const = 0;

    /* the back end of this platform: throws std::runtime_error with the reason */
    static std::unique_ptr<Repository> open(const std::string & repo, const std::string & a, const std::string & b);
};

/* the library of the back end for ekit version ("" if none) */
std::string backend_library(void);

/* a command line argument as UTF-8 (Windows: from the ANSI code page) */
std::string arg_to_utf8(const std::string & arg);

/* ekit gitdiff: the options are parsed by ekit.cpp */
struct Options
{
    std::string                 repo      = ".";
    std::string                 a, b;
    std::vector<std::string>    filters;            /* regular expressions of the paths */
    std::vector<std::string>    encodings;          /* tried in this order */
    std::string                 title;
    bool                        has_title = false;
    std::string                 out_dir   = ".";
    size_t                      width     = 0;      /* 0: auto */
    size_t                      ratio     = 60;     /* width of A [%] */
    size_t                      tab       = 4;
    std::string                 font      = "monospace";
    size_t                      font_size = 12;
    size_t                      start     = 1;      /* the first line shown (1-) */
    size_t                      count     = 100000; /* lines shown */
    bool                        hex       = false;  /* dump text files too */
    size_t                      hex_width = 16;     /* bytes on a line of a dump */
    bool                        disp_no   = false;  /* line numbers of the display */
    bool                        line_no   = true;   /* line numbers of the files */
    bool                        list      = false;  /* only list the files */
};

int run(const Options & opts);

/* version text of the libraries of gitdiff (for ekit version) */
std::string library_versions(void);

} /* namespace gitdiff */

#endif
