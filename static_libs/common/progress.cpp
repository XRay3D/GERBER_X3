#include "progress.h"

#include <atomic>

namespace {
std::atomic<int> max_;
std::atomic<int> current_;
} // namespace

void Progress::reset() {
    current_ = 0;
    max_ = 0;
}

int Progress::max() { return max_; }
void Progress::setMax(int max) { max_ = max; }
int Progress::current() { return current_; }
void Progress::setCurrent(int current) { current_ = current; }
void Progress::incCurrent() { ++current_; }
