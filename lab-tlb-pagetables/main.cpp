#include <iostream>
#include <fstream>
#include <vector>
#include <cstdint>
#include <iomanip>
#include <chrono>
#include <random>

using namespace std;
using namespace std::chrono;

// === Config ===
const int PAGE_SIZE = 4096;
const int PAGE_OFFSET_BITS = 12;
const int VPN_BITS = 20;
const int L1_BITS = 10, L2_BITS = 10;
const int PD_ENTRIES = 1 << L1_BITS;
const int PT_ENTRIES = 1 << L2_BITS;

// === Page Table Structures ===
struct PageTableEntry {
    bool valid = false;
    uint32_t frame = 0;
};

struct PageDirectoryEntry {
    bool present = false;
    PageTableEntry* pt = nullptr;
    ~PageDirectoryEntry() { if (pt) delete[] pt; }
};

PageDirectoryEntry page_directory[PD_ENTRIES];

// === Physical Memory Simulation ===
const int NUM_FRAMES = 4096;
bool frame_allocated[NUM_FRAMES] = {false};
vector<uint32_t> allocated_frames;

// === TLB ===
struct TLBEntry {
    uint32_t vpn, pfn;
    uint64_t timestamp = 0;
    bool valid = false;
};

class TLB {
    TLBEntry entries[16];
    uint64_t clock = 0;
    int hits = 0, misses = 0;
public:
    bool lookup(uint32_t vpn, uint32_t& pfn) {
        for (auto& e : entries) {
            if (e.valid && e.vpn == vpn) {
                e.timestamp = ++clock;
                pfn = e.pfn;
                hits++;
                return true;
            }
        }
        misses++;
        return false;
    }

    void insert(uint32_t vpn, uint32_t pfn) {
        int lru_idx = 0;
        uint64_t oldest = entries[0].timestamp;
        for (int i = 1; i < 16; i++) {
            if (entries[i].timestamp < oldest) {
                oldest = entries[i].timestamp;
                lru_idx = i;
            }
        }
        entries[lru_idx] = {vpn, pfn, ++clock, true};
    }

    void print_stats() {
        cout << "TLB Hits: " << hits << ", Misses: " << misses
             << ", Hit Rate: " << fixed << setprecision(2)
             << (hits * 100.0 / (hits + misses)) << "%\n";
    }
};

TLB tlb;

// === Helper Functions ===
uint32_t get_l1_index(uint32_t va) { return (va >> 22) & 0x3FF; }
uint32_t get_l2_index(uint32_t va) { return (va >> 12) & 0x3FF; }
uint32_t get_offset(uint32_t va)   { return va & 0xFFF; }
uint32_t get_vpn(uint32_t va)      { return va >> 12; }

// === Allocate Physical Frame ===
uint32_t allocate_frame() {
    static mt19937 rng(random_device{}());
    int idx;
    do {
        idx = rng() % NUM_FRAMES;
    } while (frame_allocated[idx]);
    frame_allocated[idx] = true;
    allocated_frames.push_back(idx);
    return idx;
}

// === Translation with 2-level + TLB + Faults ===
bool translate(uint32_t va, uint32_t& pa, bool& fault) {
    uint32_t vpn = get_vpn(va);
    uint32_t pfn;

    // 1. TLB lookup
    if (tlb.lookup(vpn, pfn)) {
        pa = (pfn << 12) | get_offset(va);
        return true;
    }

    // 2. Page table walk
    uint32_t l1 = get_l1_index(va);
    uint32_t l2 = get_l2_index(va);

    if (!page_directory[l1].present) {
        page_directory[l1].present = true;
        page_directory[l1].pt = new PageTableEntry[PT_ENTRIES];
    }

    PageTableEntry& pte = page_directory[l1].pt[l2];

    if (!pte.valid) {
        fault = true;
        cout << "PAGE FAULT: VA 0x" << hex << va << " → allocating frame\n";
        pfn = allocate_frame();
        pte.valid = true;
        pte.frame = pfn;
    } else {
        pfn = pte.frame;
    }

    // 3. Update TLB
    tlb.insert(vpn, pfn);

    pa = (pfn << 12) | get_offset(va);
    return true;
}

// === Main ===
int main() {
    vector<uint32_t> addresses;
    ifstream fin("addresses.txt");
    uint32_t addr;

    while (fin >> hex >> addr) {
        addresses.push_back(addr);
    }
    fin.close();

    cout << "Starting translation with 2-level PT + TLB (16-entry LRU)\n\n";

    auto start = high_resolution_clock::now();

    int faults = 0;
    for (uint32_t va : addresses) {
        uint32_t pa;
        bool fault = false;
        translate(va, pa, fault);
        if (fault) faults++;

        cout << "VA: 0x" << setw(8) << setfill('0') << hex << va
             << " → PA: 0x" << setw(8) << setfill('0') << hex << pa << "\n";
    }

    auto end = high_resolution_clock::now();
    auto duration = duration_cast<microseconds>(end - start);

    cout << "\n=== SUMMARY ===\n";
    cout << "Total Addresses: " << addresses.size() << "\n";
    cout << "Page Faults: " << faults << "\n";
    cout << "Translation Time: " << duration.count() << " µs\n";
    tlb.print_stats();

    return 0;
}
