/*
多线程-线程的安全问题 , nginx内存池中 , 一个线程中, 可以创建一个独立的 nginx 来使用 
移植SGI STL 二级空间配置器内存池源码 , 模板实现的
空间配置器 => 容器使用的 => 容器产生的对象是很有可能在多个线程中去操作的 
*/
#include "00. head file.hpp"


template<typename T> 
class MyAllocator {
public:
    using value_type = T;
    //开辟内存
    T* allocate(size_t __n) { 
        __n = __n * sizeof(T);

        void* __ret = 0;

        if (__n > (size_t) _MAX_BYTES) {
            __ret = malloc(__n);
        }
        else {
            _Obj* volatile* __my_free_list
                = _S_free_list + _S_freelist_index(__n);
            
            std::lock_guard<std::mutex> guard(mtx);
            _Obj* __result =  *__my_free_list;
            if (__result == 0)
                __ret = _S_refill(_S_round_up(__n));
            else {
                *__my_free_list = __result -> _M_free_list_link;
                __ret = __result;
            }
        }

        return (T*)__ret;
    }
    // 释放内存
    void deallocate(T* __p , size_t __n) {
        if (__n > (size_t) _MAX_BYTES)
            free(__p);
        else {
            _Obj* volatile *  __my_free_list
                = _S_free_list + _S_freelist_index(__n);
            _Obj* __q = (_Obj*)__p;

            std::lock_guard<std::mutex> guard(mtx);

            __q -> _M_free_list_link = *__my_free_list;
            *__my_free_list = __q;
        }
    }
    //内存扩容缩容 
    void* reallocate(void* __p , size_t __old_sz , size_t __new_sz) {
        void* __result;
        size_t __copy_sz;

        if (__old_sz > (size_t) _MAX_BYTES && __new_sz > (size_t) _MAX_BYTES) {
            return(realloc(__p, __new_sz));
        }
        if (_S_round_up(__old_sz) == _S_round_up(__new_sz)) return(__p);
        __result = allocate(__new_sz);
        __copy_sz = __new_sz > __old_sz? __old_sz : __new_sz;
        memcpy(__result, __p, __copy_sz);
        deallocate(__p, __old_sz);
        return(__result);
    }
    // 对象构造 
    void construct(T* __p , const T &val) {
        new (__p) T(val);
    }
    // 对象的析构 
    void destroy(T* __p) {
        __p->~T();
    }

private:
    enum {_ALIGN = 8}; // 自由链表是从 8 字节开始的 , 以 8 字节为对齐方式 , 一直扩容到128 
    enum {_MAX_BYTES = 128}; // 内存池最大的 chunk 块 
    enum {_NFREELISTS = 16}; // _MAX_BYTES/_ALIGN

    // 每一个 chunk 的头信息 , _M_free_list_link 存储下一个chunk块的地址 
    union _Obj {
        union _Obj* _M_free_list_link; 
        char _M_client_data[1];    /* The client sees this.        */
    };

    // Chunk allocation state. 已分配的内存chunk块的使用情况 
    static char* _S_start_free;
    static char* _S_end_free;
    static size_t _S_heap_size;

    // _S_free_list 表示
    static _Obj* volatile _S_free_list[_NFREELISTS]; 

    // 内存池基于 freelist 实现 , 需要考虑线程安全 
    static std::mutex mtx;

    // 将 __bytes 上调至最邻近的 8 的倍数 
    static size_t _S_round_up(size_t __bytes) { 
        return (((__bytes) + (size_t) _ALIGN-1) & ~((size_t) _ALIGN - 1)); 
    }
    // 返回 __bytes 大小的小额区块位于 free_list 中的编号 
    static size_t _S_freelist_index(size_t __bytes) {
        return (((__bytes) + (size_t)_ALIGN-1)/(size_t)_ALIGN - 1);
    }


    // 主要是把分配好的 chunk 进行连接的
    static void* _S_refill(size_t __n)
    {
        int __nobjs = 20; // 节点的个数
        char* __chunk = _S_chunk_alloc(__n, __nobjs);
        _Obj* volatile* __my_free_list;
        _Obj* __result;
        _Obj* __current_obj;
        _Obj* __next_obj;
        int __i;

        if (1 == __nobjs) return(__chunk);
        __my_free_list = _S_free_list + _S_freelist_index(__n);

        /* Build free list in chunk */
        __result = (_Obj*)__chunk;
        *__my_free_list = __next_obj = (_Obj*)(__chunk + __n);
        for (__i = 1; ; __i++) {
            __current_obj = __next_obj;
            __next_obj = (_Obj*)((char*)__next_obj + __n);
            if (__nobjs - 1 == __i) {
                __current_obj -> _M_free_list_link = 0;
                break;
            } else {
                __current_obj -> _M_free_list_link = __next_obj;
            }
        }
        return(__result);
    }

    static char*_S_chunk_alloc(size_t __size , int& __nobjs)
    {
        char* __result;
        size_t __total_bytes = __size * __nobjs;
        size_t __bytes_left = _S_end_free - _S_start_free;

        if (__bytes_left >= __total_bytes) {
            __result = _S_start_free;
            _S_start_free += __total_bytes;
            return(__result);
        } else if (__bytes_left >= __size) {
            __nobjs = (int)(__bytes_left/__size);
            __total_bytes = __size * __nobjs;
            __result = _S_start_free;
            _S_start_free += __total_bytes;
            return(__result);
        } else {
            size_t __bytes_to_get = 
        2 * __total_bytes + _S_round_up(_S_heap_size >> 4);
            // Try to make use of the left-over piece.
            if (__bytes_left > 0) {
                _Obj* volatile* __my_free_list =
                            _S_free_list + _S_freelist_index(__bytes_left);

                ((_Obj*)_S_start_free) -> _M_free_list_link = *__my_free_list;
                *__my_free_list = (_Obj*)_S_start_free;
            }
            _S_start_free = (char*)malloc(__bytes_to_get);
            if (0 == _S_start_free) {
                size_t __i;
                _Obj* volatile* __my_free_list;
            _Obj* __p;
                // Try to make do with what we have.  That can't
                // hurt.  We do not try smaller requests, since that tends
                // to result in disaster on multi-process machines.
                for (__i = __size;
                    __i <= (size_t) _MAX_BYTES;
                    __i += (size_t) _ALIGN) {
                    __my_free_list = _S_free_list + _S_freelist_index(__i);
                    __p = *__my_free_list;
                    if (0 != __p) {
                        *__my_free_list = __p -> _M_free_list_link;
                        _S_start_free = (char*)__p;
                        _S_end_free = _S_start_free + __i;
                        return(_S_chunk_alloc(__size, __nobjs));
                        // Any leftover piece will eventually make it to the
                        // right free list.
                    }
                }
            _S_end_free = 0;	// In case of exception.
                _S_start_free = (char*)malloc(__bytes_to_get);
                // This should either throw an
                // exception or remedy the situation.  Thus we assume it
                // succeeded.
            }
            _S_heap_size += __bytes_to_get;
            _S_end_free = _S_start_free + __bytes_to_get;
            return(_S_chunk_alloc(__size, __nobjs));
        }
    }

};

template <typename T>
char* MyAllocator<T>::_S_start_free = nullptr;

template <typename T>
char* MyAllocator<T>::_S_end_free = nullptr;

template <typename T>
size_t MyAllocator<T>::_S_heap_size = 0;

template <typename T>
typename MyAllocator<T>::_Obj* volatile MyAllocator<T>::_S_free_list[_NFREELISTS] = {nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr , nullptr};

template <typename T>
std::mutex MyAllocator<T>::mtx;