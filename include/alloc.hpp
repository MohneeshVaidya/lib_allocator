#ifndef alloc_hpp_
#define alloc_hpp_


#include <cstddef>


struct Allocator;


Allocator* make_allocator(size_t capacity);
void* destroy_allocator(Allocator *allocator);
void* allocator_malloc(Allocator *allocator, size_t bytes);
void* allocator_calloc(Allocator *allocator, size_t num, size_t size);
void* allocator_realloc(Allocator *allocator, void *ptr, size_t bytes);
void allocator_free(Allocator *allocator, void *ptr);


#endif // allocator_hpp_
