#include "alloc.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>


static size_t tests_passed = 0;


// ------------------------------------------------------------
// Test harness
// ------------------------------------------------------------

#define TEST(name)                                      \
do {                                                \
    std::printf("[ RUN      ] %s\n", #name);        \
    name();                                         \
    ++tests_passed;                                 \
    std::printf("[       OK ] %s\n\n", #name);      \
} while (0)


// ------------------------------------------------------------
// Allocator lifecycle
// ------------------------------------------------------------

static void test_create_destroy() {
    Allocator *allocator = make_allocator(1024);

    assert(allocator != nullptr);

    destroy_allocator(allocator);
}


static void test_null_allocator() {
    assert(allocator_malloc(nullptr, 32) == nullptr);
    assert(allocator_calloc(nullptr, 4, 8) == nullptr);
    assert(allocator_realloc(nullptr, nullptr, 32) == nullptr);

    allocator_free(nullptr, nullptr);
}


// ------------------------------------------------------------
// malloc
// ------------------------------------------------------------

static void test_malloc() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    void *ptr = allocator_malloc(allocator, 64);

    assert(ptr != nullptr);

    destroy_allocator(allocator);
}


static void test_multiple_allocations() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    void *a = allocator_malloc(allocator, 64);
    void *b = allocator_malloc(allocator, 64);
    void *c = allocator_malloc(allocator, 64);

    assert(a != nullptr);
    assert(b != nullptr);
    assert(c != nullptr);

    assert(a != b);
    assert(b != c);
    assert(a != c);

    destroy_allocator(allocator);
}


static void test_allocation_failure() {
    Allocator *allocator = make_allocator(128);
    assert(allocator != nullptr);

    void *ptr = allocator_malloc(allocator, 4096);

    assert(ptr == nullptr);

    // Allocator should remain usable after failure.
    ptr = allocator_malloc(allocator, 32);

    assert(ptr != nullptr);

    destroy_allocator(allocator);
}


// ------------------------------------------------------------
// calloc
// ------------------------------------------------------------

static void test_calloc_zero_initialization() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    constexpr size_t COUNT = 64;

    auto *ptr = static_cast<std::uint8_t*>(
        allocator_calloc(allocator, COUNT, sizeof(std::uint8_t))
    );

    assert(ptr != nullptr);

    for (size_t i = 0; i < COUNT; ++i) {
        assert(ptr[i] == 0);
    }

    destroy_allocator(allocator);
}


static void test_calloc_multiple_elements() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    constexpr size_t COUNT = 16;

    auto *ptr = static_cast<std::uint32_t*>(
        allocator_calloc(allocator, COUNT, sizeof(std::uint32_t))
    );

    assert(ptr != nullptr);

    for (size_t i = 0; i < COUNT; ++i) {
        assert(ptr[i] == 0);
    }

    destroy_allocator(allocator);
}


// ------------------------------------------------------------
// free
// ------------------------------------------------------------

static void test_free_and_reallocate() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    void *a = allocator_malloc(allocator, 128);
    void *b = allocator_malloc(allocator, 128);

    assert(a != nullptr);
    assert(b != nullptr);

    allocator_free(allocator, a);

    void *c = allocator_malloc(allocator, 64);

    assert(c != nullptr);

    destroy_allocator(allocator);
}


static void test_free_nullptr() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    allocator_free(allocator, nullptr);

    void *ptr = allocator_malloc(allocator, 64);

    assert(ptr != nullptr);

    destroy_allocator(allocator);
}


// ------------------------------------------------------------
// Free block coalescing
// ------------------------------------------------------------

static void test_coalesce_left_and_right() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    void *a = allocator_malloc(allocator, 128);
    void *b = allocator_malloc(allocator, 128);
    void *c = allocator_malloc(allocator, 128);

    assert(a && b && c);

    allocator_free(allocator, a);
    allocator_free(allocator, c);

    // Free the middle block. It should merge with both neighbours.
    allocator_free(allocator, b);

    // The resulting free region should accommodate this allocation.
    void *d = allocator_malloc(allocator, 400);

    assert(d != nullptr);

    destroy_allocator(allocator);
}


static void test_coalesce_multiple_blocks() {
    Allocator *allocator = make_allocator(2048);
    assert(allocator != nullptr);

    void *blocks[6];

    for (size_t i = 0; i < 6; ++i) {
        blocks[i] = allocator_malloc(allocator, 128);
        assert(blocks[i] != nullptr);
    }

    for (size_t i = 0; i < 6; ++i) {
        allocator_free(allocator, blocks[i]);
    }

    // All adjacent free blocks should have coalesced.
    void *large = allocator_malloc(allocator, 1000);

    assert(large != nullptr);

    destroy_allocator(allocator);
}


// ------------------------------------------------------------
// realloc
// ------------------------------------------------------------

static void test_realloc_null_pointer() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    void *ptr = allocator_realloc(allocator, nullptr, 64);

    assert(ptr != nullptr);

    destroy_allocator(allocator);
}


static void test_realloc_shrink() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    auto *ptr = static_cast<std::uint8_t*>(
        allocator_malloc(allocator, 256)
    );

    assert(ptr != nullptr);

    for (size_t i = 0; i < 256; ++i) {
        ptr[i] = static_cast<std::uint8_t>(i);
    }

    auto *resized = static_cast<std::uint8_t*>(
        allocator_realloc(allocator, ptr, 64)
    );

    assert(resized != nullptr);

    for (size_t i = 0; i < 64; ++i) {
        assert(resized[i] == static_cast<std::uint8_t>(i));
    }

    destroy_allocator(allocator);
}


static void test_realloc_grow() {
    Allocator *allocator = make_allocator(1024);
    assert(allocator != nullptr);

    auto *ptr = static_cast<std::uint8_t*>(
        allocator_malloc(allocator, 64)
    );

    assert(ptr != nullptr);

    for (size_t i = 0; i < 64; ++i) {
        ptr[i] = static_cast<std::uint8_t>(i);
    }

    auto *resized = static_cast<std::uint8_t*>(
        allocator_realloc(allocator, ptr, 256)
    );

    assert(resized != nullptr);

    for (size_t i = 0; i < 64; ++i) {
        assert(resized[i] == static_cast<std::uint8_t>(i));
    }

    destroy_allocator(allocator);
}


static void test_realloc_grow_failure_preserves_original() {
    Allocator *allocator = make_allocator(256);
    assert(allocator != nullptr);

    auto *ptr = static_cast<std::uint8_t*>(
        allocator_malloc(allocator, 64)
    );

    assert(ptr != nullptr);

    for (size_t i = 0; i < 64; ++i) {
        ptr[i] = static_cast<std::uint8_t>(i + 1);
    }

    void *resized = allocator_realloc(allocator, ptr, 4096);

    assert(resized == nullptr);

    // Failed realloc must preserve the original allocation.
    for (size_t i = 0; i < 64; ++i) {
        assert(ptr[i] == static_cast<std::uint8_t>(i + 1));
    }

    destroy_allocator(allocator);
}


static void test_realloc_preserves_data() {
    Allocator *allocator = make_allocator(2048);
    assert(allocator != nullptr);

    constexpr size_t OLD_SIZE = 128;
    constexpr size_t NEW_SIZE = 512;

    auto *ptr = static_cast<std::uint8_t*>(
        allocator_malloc(allocator, OLD_SIZE)
    );

    assert(ptr != nullptr);

    for (size_t i = 0; i < OLD_SIZE; ++i) {
        ptr[i] = static_cast<std::uint8_t>(i ^ 0x5A);
    }

    auto *resized = static_cast<std::uint8_t*>(
        allocator_realloc(allocator, ptr, NEW_SIZE)
    );

    assert(resized != nullptr);

    for (size_t i = 0; i < OLD_SIZE; ++i) {
        assert(resized[i] == static_cast<std::uint8_t>(i ^ 0x5A));
    }

    destroy_allocator(allocator);
}


// ------------------------------------------------------------
// Main
// ------------------------------------------------------------

int main() {
    TEST(test_create_destroy);
    TEST(test_null_allocator);

    TEST(test_malloc);
    TEST(test_multiple_allocations);
    TEST(test_allocation_failure);

    TEST(test_calloc_zero_initialization);
    TEST(test_calloc_multiple_elements);

    TEST(test_free_and_reallocate);
    TEST(test_free_nullptr);

    TEST(test_coalesce_left_and_right);
    TEST(test_coalesce_multiple_blocks);

    TEST(test_realloc_null_pointer);
    TEST(test_realloc_shrink);
    TEST(test_realloc_grow);
    TEST(test_realloc_grow_failure_preserves_original);
    TEST(test_realloc_preserves_data);

    std::printf("====================================\n");
    std::printf("Tests passed: %zu\n", tests_passed);
    std::printf("====================================\n");

    return 0;
}
