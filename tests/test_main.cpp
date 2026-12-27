#include <iostream>
#include <string>
#include <vector>

struct TestCase {
    std::string name;
    void (*fn)();
};

static std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

void register_test(const char* name, void (*fn)()) {
    registry().push_back({name, fn});
}

void test_fail(const char* expr, const char* file, int line) {
    throw std::string("ASSERTION FAILED: ") + expr + " (" + file + ":" + std::to_string(line) + ")";
}

int main() {
    int passed = 0;
    int failed = 0;
    for (const auto& t : registry()) {
        try {
            t.fn();
            std::cout << "[PASS] " << t.name << "\n";
            ++passed;
        } catch (const std::string& err) {
            std::cerr << "[FAIL] " << t.name << " -> " << err << "\n";
            ++failed;
        } catch (const std::exception& ex) {
            std::cerr << "[FAIL] " << t.name << " -> exception: " << ex.what() << "\n";
            ++failed;
        }
    }
    std::cout << "\nSummary: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
