#include "alloc.hpp"
#include <cstdint>
#include <cstring>
#include <limits>


using byte_t = std::byte;


struct Header {
    size_t capacity;
    bool is_allocated;
};


struct FreeHeader {
    Header header;
    FreeHeader *prev;
    FreeHeader *next;
};


struct Footer {
    size_t capacity;
};


constexpr size_t HEADER_SIZE = sizeof(Header);
constexpr size_t FREE_HEADER_SIZE = sizeof(FreeHeader);
constexpr size_t FOOTER_SIZE = sizeof(Footer);
constexpr size_t HEADER_FOOTER_SIZE = HEADER_SIZE + FOOTER_SIZE;
constexpr size_t FREE_HEADER_FOOTER_SIZE = FREE_HEADER_SIZE + FOOTER_SIZE;
constexpr size_t MIN_FREE_BLOCK_SIZE = 1 + FREE_HEADER_FOOTER_SIZE;


struct Allocator {
    byte_t *buffer;
    size_t capacity;
    FreeHeader *head;
};


static Footer *get_footer(void *block, size_t capacity) {
    return (Footer*)((byte_t*)block + capacity - FOOTER_SIZE);
}


static void initialize_free_block(byte_t *block, size_t capacity, FreeHeader *prev = nullptr, FreeHeader *next = nullptr) {
    Header *header = (Header*)block;
    header->capacity = capacity;
    header->is_allocated = false;

    FreeHeader *free_header = (FreeHeader*)block;
    free_header->prev = prev;
    free_header->next = next;

    Footer *footer = get_footer(block, capacity);
    footer->capacity = capacity;
}


static void initialize_block(byte_t *block, size_t capacity) {
    Header *header = (Header*)block;
    header->capacity = capacity;
    header->is_allocated = true;
    Footer *footer = get_footer(block, capacity);
    footer->capacity = capacity;

}


Allocator* make_allocator(size_t capacity) {
    if (capacity > std::numeric_limits<size_t>::max() - FREE_HEADER_FOOTER_SIZE) {
        return nullptr;
    }

    Allocator *allocator = new Allocator;
    if (!allocator) {
        return nullptr;
    }

    allocator->capacity = capacity + FREE_HEADER_FOOTER_SIZE;
    allocator->buffer = new byte_t[allocator->capacity];

    initialize_free_block(allocator->buffer, allocator->capacity);

    allocator->head = (FreeHeader*)allocator->buffer;

    return allocator;
}


void* destroy_allocator(Allocator *allocator) {
    if (allocator) {
        if (allocator->buffer) {
            delete[] allocator->buffer;
        }
        delete allocator;
    }
    return nullptr;
}


static FreeHeader* get_first_fit(Allocator *allocator, size_t bytes) {
    FreeHeader *header = allocator->head;
    while (header && header->header.capacity < bytes) {
        header = header->next;
    }
    return header;
}



static void remove_block(FreeHeader *block, FreeHeader **head) {
    if (!block || !head) {
        return;
    }

    FreeHeader *prev = block->prev;
    FreeHeader *next = block->next;

    if (prev) {
        prev->next = next;
    } else {
        *head = next;
    }
    if (next) next->prev = prev;
}


static void replace_block(FreeHeader *block, FreeHeader *new_block, FreeHeader **head) {
    if (!block || !new_block || !head) {
        return;
    }

    FreeHeader *prev = block->prev;
    FreeHeader *next = block->next;

    new_block->prev = prev;
    new_block->next = next;

    if (prev) {
        prev->next = new_block;
    } else {
        *head = new_block;
    }
    if (next) next->prev = new_block;
}


static void* try_alloc(Allocator *allocator, size_t bytes) {
    FreeHeader *free_block = get_first_fit(allocator, bytes);
    if (!free_block) {
        return nullptr;
    }

    Header *header = (Header*)free_block;
    header->is_allocated = true;

    if (free_block->header.capacity - bytes < MIN_FREE_BLOCK_SIZE) {
        remove_block(free_block, &allocator->head);
    } else {
        size_t new_capacity = free_block->header.capacity - bytes;
        byte_t *new_free_block = (byte_t*)free_block + bytes;

        initialize_free_block(new_free_block, new_capacity);

        replace_block(free_block, (FreeHeader*)new_free_block, &allocator->head);

        initialize_block((byte_t*)free_block, bytes);
    }

    return (byte_t*)free_block + HEADER_SIZE;
}


static void* alloc(Allocator *allocator, size_t bytes) {
    if (!allocator) {
        return nullptr;
    }

    if (bytes > std::numeric_limits<size_t>::max() - HEADER_FOOTER_SIZE) {
        return nullptr;
    }
    size_t bytes_to_alloc = bytes + HEADER_FOOTER_SIZE;

    return try_alloc(allocator, bytes_to_alloc);
}


void* allocator_malloc(Allocator *allocator, size_t bytes) {
    return alloc(allocator, bytes);
}


void* allocator_calloc(Allocator *allocator, size_t num, size_t size) {
    if (size == 0) {
        return nullptr;
    }

    if (num > std::numeric_limits<size_t>::max() / size) {
        return nullptr;
    }
    size_t bytes = num * size;

    uint8_t *ptr = (uint8_t*)alloc(allocator, bytes);
    if (!ptr) {
        return nullptr;
    }

    for (size_t i = 0; i < bytes; i++) {
        *(ptr + i) = 0;
    }

    return ptr;
}


static bool is_withing_bounds(Allocator *allocator, void *ptr) {
    void *lower = allocator->buffer;
    void *upper = allocator->buffer + allocator->capacity;
    return lower <= ptr && ptr < upper;
}


static void* get_prev_block(byte_t *block, void *lower) {
    if (block == lower) {
        return nullptr;
    }

    Footer *footer = (Footer*)(block - FOOTER_SIZE);
    return block - footer->capacity;
}


static FreeHeader* merge_left(FreeHeader *block, void *lower, FreeHeader **head) {
    FreeHeader *prev_block = (FreeHeader*)get_prev_block((byte_t*)block, lower);

    if (!prev_block) {
        block->prev = nullptr;
        *head = block;
        return block;
    }

    if (!prev_block->header.is_allocated) {
        size_t capacity = prev_block->header.capacity + block->header.capacity;
        initialize_free_block((byte_t*)prev_block, capacity, prev_block->prev, prev_block->next);
        return prev_block;
    }

    while (prev_block && prev_block->header.is_allocated) {
        prev_block = (FreeHeader*)get_prev_block((byte_t*)prev_block, lower);
    }

    block->prev = prev_block;
    if (prev_block) {
        prev_block->next = block;
    } else {
        *head = block;
    }

    return block;
}


static void* get_next_block(byte_t *block, void *upper) {
    if (block + ((Header*)block)->capacity == upper) {
        return nullptr;
    }

    return block + ((Header*)block)->capacity;
}


static FreeHeader* merge_right(FreeHeader *block, void *upper) {
    FreeHeader *next_block = (FreeHeader*)get_next_block((byte_t*)block, upper);

    if (!next_block) {
        block->next = nullptr;
        return block;
    }

    if (!next_block->header.is_allocated) {
        size_t capacity = block->header.capacity + next_block->header.capacity;
        FreeHeader *next_block_next = next_block->next;
        initialize_free_block((byte_t*)block, capacity, block->prev, next_block_next);
        if (next_block_next) next_block_next->prev = block;
        return block;
    }

    while (next_block && next_block->header.is_allocated) {
        next_block = (FreeHeader*)get_next_block((byte_t*)next_block, upper);
    }

    block->next = next_block;
    if (next_block) next_block->prev = block;

    return block;
}


static void* handle_lte(Header *block, size_t bytes, Allocator *allocator) {
    if (block->capacity - bytes < MIN_FREE_BLOCK_SIZE) {
        return (byte_t*)block + HEADER_SIZE;
    }

    size_t capacity = block->capacity - bytes;

    initialize_block((byte_t*)block, bytes);

    FreeHeader *free_block = (FreeHeader*)((byte_t*)block + bytes);
    initialize_free_block((byte_t*)free_block, capacity);
    free_block = merge_left(free_block, allocator->buffer, &allocator->head);
    (void)merge_right(free_block, allocator->buffer + allocator->capacity);

    return (byte_t*)block + HEADER_SIZE;
}


void* allocator_realloc(Allocator *allocator, void *ptr, size_t bytes) {
    if (!allocator) {
        return nullptr;
    }

    if (!ptr) {
        return alloc(allocator, bytes);
    }

    Header *block = (Header*)((byte_t*)ptr - HEADER_SIZE);

    size_t bytes_to_alloc = bytes + HEADER_FOOTER_SIZE;

    if (block->capacity >= bytes_to_alloc) {
        return handle_lte(block, bytes_to_alloc, allocator);
    }

    void *upper = (byte_t*)allocator->buffer + allocator->capacity;

    FreeHeader *next_block = (FreeHeader*)get_next_block((byte_t*)block, upper);

    size_t capacity = 0;

    if (next_block) {
        capacity = block->capacity + next_block->header.capacity;
    }

    if (
            !next_block
        ||  next_block->header.is_allocated
        ||  capacity < bytes_to_alloc
        ||  (capacity - bytes_to_alloc < MIN_FREE_BLOCK_SIZE)
    ) {
        void *new_ptr = try_alloc(allocator, bytes_to_alloc);
        if (!new_ptr) {
            return nullptr;
        }
        memcpy(new_ptr, ptr, block->capacity - HEADER_FOOTER_SIZE);
        allocator_free(allocator, ptr);
        return new_ptr;
    }

    FreeHeader *prev = next_block->prev;
    FreeHeader *next = next_block->next;

    initialize_block((byte_t*)block, bytes_to_alloc);

    FreeHeader* free_block = (FreeHeader*)((byte_t*)block + bytes_to_alloc);
    initialize_free_block((byte_t*)free_block, capacity, prev, next);

    if (prev) {
        prev->next = free_block;
    } else {
        allocator->head = free_block;
    }

    if (next) next->prev = free_block;

    return ptr;
}


void allocator_free(Allocator *allocator, void *ptr) {
    if (!allocator || !ptr) {
        return;
    }

    if (!is_withing_bounds(allocator, ptr)) {
        return;
    }

    FreeHeader *block = (FreeHeader*)((byte_t*)ptr - HEADER_SIZE);
    block->header.is_allocated = false;
    block = merge_left(block, allocator->buffer, &allocator->head);
    (void)merge_right(block, allocator->buffer + allocator->capacity);
}
