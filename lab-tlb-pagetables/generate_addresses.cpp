// ...existing code...
#include <fstream>
#include <random>
#include <iostream>
using namespace std;

int main() {
    ofstream fout("addresses.txt");
    mt19937 rng(42);
    uniform_int_distribution<uint32_t> dist(0, 0xFFFFFFFF);

    // Hot region: 100 pages
    uniform_int_distribution<uint32_t> hot(0x70000000, 0x700FFFFF);

    int total = 1000;
    int hot_count = 0;

    for (int i = 0; i < total; i++) {
        uint32_t va = (i < 700) ? hot(rng) : dist(rng);
        if (i < 700) ++hot_count;
        fout << hex << "0x" << va << "\n";
    }

    cout << "Wrote " << total << " addresses to addresses.txt (hot=" << hot_count
         << ", random=" << (total - hot_count) << ")\n";
}