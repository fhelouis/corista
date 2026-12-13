// FCP CORISTA - ciclo diviso fra i processori. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>
namespace corista {
template <class F> void parallelFor(size_t n, size_t grain, F f) {  // f(inizio, fine)
    const size_t T = std::min<size_t>(std::max(1u, std::thread::hardware_concurrency()), n / std::max<size_t>(1, grain) + 1);
    std::atomic<size_t> at{0};
    auto run = [&] { for (size_t b; (b = at.fetch_add(grain)) < n;) f(b, std::min(n, b + grain)); };
    std::vector<std::thread> th;
    for (size_t i = 1; i < T; ++i) th.emplace_back(run);
    run();
    for (auto& t : th) t.join();
}
}  // namespace corista
