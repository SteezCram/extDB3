#ifdef TBB_MALLOC

#include <new>
#include <tbb/scalable_allocator.h>

// Intel TBB scalable allocator overrides (optional, disabled by default on Linux)

void* operator new (size_t size)
{
	if (size == 0) size = 1;
	void* ptr = scalable_malloc(size);
	if (ptr == nullptr) {
		throw std::bad_alloc();
	}
	return ptr;
}

void* operator new[] (size_t size)
{
	if (size == 0) size = 1;
	void* ptr = scalable_malloc(size);
	if (ptr == nullptr) {
		throw std::bad_alloc();
	}
	return ptr;
}

void* operator new (size_t size, const std::nothrow_t&) noexcept
{
	if (size == 0) size = 1;
	if (void* ptr = scalable_malloc(size))
		return ptr;
	return nullptr;
}

void* operator new[] (size_t size, const std::nothrow_t&) noexcept
{
	return operator new (size, std::nothrow);
}

void operator delete (void* ptr) noexcept
{
	if (ptr != nullptr) {
		scalable_free(ptr);
	}
}

void operator delete[] (void* ptr) noexcept
{
	operator delete (ptr);
}

void operator delete (void* ptr, const std::nothrow_t&) noexcept
{
	if (ptr != nullptr) {
		scalable_free(ptr);
	}
}

void operator delete[] (void* ptr, const std::nothrow_t&) noexcept
{
	operator delete(ptr, std::nothrow);
}

#endif
