// Minimal test runner. Every TEST runs in its own forked process: the firmware is a pile of globals (and the
// fakes are too), so a fresh process per test is the only reset that cannot leak state between tests.
//
//   TEST("name") { ... }     must pass
//   XTEST("name") { ... }    known bug: must FAIL today; if it starts passing the run fails ("remove the X")
#pragma once

#include <csignal>
#include <cstdint>
#include <exception>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>
#include <sys/wait.h>
#include <unistd.h>

struct Failure { std::string msg; };

struct Case { const char* name; void (*fn)(); bool xfail; };
inline std::vector<Case>& cases() { static std::vector<Case> v; return v; }
struct Registrar { Registrar(const char* n, void (*f)(), bool x) { cases().push_back({n, f, x}); } };

#define HARNESS_CAT2(a, b) a##b
#define HARNESS_CAT(a, b) HARNESS_CAT2(a, b)
#define HARNESS_CASE(name, xfail)                                                                           \
    static void HARNESS_CAT(test_, __LINE__)();                                                             \
    static Registrar HARNESS_CAT(reg_, __LINE__)(name, HARNESS_CAT(test_, __LINE__), xfail);                \
    static void HARNESS_CAT(test_, __LINE__)()
#define TEST(name) HARNESS_CASE(name, false)
#define XTEST(name) HARNESS_CASE(name, true)

[[noreturn]] inline void fail(const char* file, int line, const std::string& what) {
    std::ostringstream o;
    o << file << ":" << line << ": " << what;
    throw Failure{o.str()};
}

template <class T> std::string show(const T& v) {
    if constexpr (std::is_same_v<T, std::string>) return "\"" + v + "\"";
    else if constexpr (std::is_same_v<T, bool>) return v ? "true" : "false";
    else if constexpr (std::is_same_v<T, std::vector<uint8_t>>) {
        std::string s = "[";
        char b[8];
        for (size_t i = 0; i < v.size(); i++) { snprintf(b, sizeof b, i ? " %02X" : "%02X", v[i]); s += b; }
        return s + "]";
    } else if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) return std::to_string((long long)v);
    else if constexpr (std::is_floating_point_v<T>) return std::to_string(v);
    else { std::ostringstream o; o << v; return o.str(); }
}

template <class A, class B>
void checkEq(const char* file, int line, const char* ea, const char* eb, const A& a, const B& b) {
    if (!(a == b)) fail(file, line, std::string(ea) + " == " + eb + "\n      left:  " + show(a) + "\n      right: " + show(b));
}

inline std::string tail(const std::string& s, size_t n = 700) { return s.size() > n ? "…" + s.substr(s.size() - n) : s; }

#define CHECK(cond) do { if (!(cond)) fail(__FILE__, __LINE__, "CHECK(" #cond ")"); } while (0)
#define CHECK_EQ(a, b) checkEq(__FILE__, __LINE__, #a, #b, (a), (b))
#define CHECK_HAS(hay, needle) do { const std::string h_ = (hay), n_ = (needle); \
    if (h_.find(n_) == std::string::npos) fail(__FILE__, __LINE__, "expected to contain \"" + n_ + "\", got:\n" + tail(h_)); } while (0)
#define CHECK_LACKS(hay, needle) do { const std::string h_ = (hay), n_ = (needle); \
    if (h_.find(n_) != std::string::npos) fail(__FILE__, __LINE__, "expected NOT to contain \"" + n_ + "\", got:\n" + tail(h_)); } while (0)

inline int countOf(const std::string& hay, const std::string& needle) {
    int n = 0;
    for (size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + needle.size())) n++;
    return n;
}

inline int runAll(int argc, char** argv) {
    const std::string filter = argc > 1 ? argv[1] : "";
    int passed = 0, xfailed = 0, failed = 0;
    std::vector<std::string> bad;

    for (const Case& c : cases()) {
        if (!filter.empty() && std::string(c.name).find(filter) == std::string::npos) continue;

        int fds[2];
        if (pipe(fds) != 0) return 2;
        fflush(stdout);
        const pid_t pid = fork();
        if (pid == 0) {
            close(fds[0]);
            dup2(fds[1], 1);
            dup2(fds[1], 2);
            alarm(20);
            try { c.fn(); _exit(0); }
            catch (const Failure& f) { printf("%s\n", f.msg.c_str()); fflush(stdout); _exit(1); }
            catch (const std::exception& e) { printf("exception: %s\n", e.what()); fflush(stdout); _exit(1); }
        }
        close(fds[1]);
        std::string output;
        char buf[4096];
        for (ssize_t n; (n = read(fds[0], buf, sizeof buf)) > 0;) output.append(buf, (size_t)n);
        close(fds[0]);
        int status = 0;
        waitpid(pid, &status, 0);

        const bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
        std::string detail = output;
        if (WIFSIGNALED(status)) detail += "killed by signal " + std::to_string(WTERMSIG(status)) + (WTERMSIG(status) == SIGALRM ? " (timeout)" : "") + "\n";

        auto indent = [](const std::string& s) { std::string r, line; std::istringstream in(s); while (std::getline(in, line)) r += "      " + line + "\n"; return r; };

        if (ok && !c.xfail) { passed++; printf("  ok      %s\n", c.name); }
        else if (!ok && c.xfail) { xfailed++; printf("  xfail   %s\n%s", c.name, indent(detail).c_str()); }
        else if (ok && c.xfail) { failed++; bad.push_back(c.name); printf("  XPASS   %s   (known bug fixed? drop the X)\n", c.name); }
        else { failed++; bad.push_back(c.name); printf("  FAIL    %s\n%s", c.name, indent(detail).c_str()); }
        fflush(stdout);
    }

    printf("\n%d passed, %d known-bug (xfail), %d failed\n", passed, xfailed, failed);
    return failed ? 1 : 0;
}
