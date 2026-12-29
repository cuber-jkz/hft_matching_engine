#include "lob/memory/system_memory_pool_warmup.hpp"
#include <benchmark/benchmark.h>

int main(int argc, char** argv) {
    (void) lob::memory::warm_system_memory_pool();

    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv)) {
        return 1;
    }
    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
    return 0;
}
