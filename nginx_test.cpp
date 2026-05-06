#include "nginx_recode.cpp"

typedef struct Data stData;
struct Data
{
    char *ptr;
    FILE *pfile;
};

void func1(void *p)
{
    char* p1 = (char*)p;
    printf("free ptr p;mem!");
    free(p1);
}
void func2(void *pf)
{
    FILE* p = (FILE*)pf;
    printf("close file!");
    fclose(p);
}
int main()
{
	// 512 - sizeof(ngx_pool_t) - 4095   =>   max
    ngx_mem_pool mempool;

    if(nullptr == mempool.ngx_create_pool(512))
    {
        printf("ngx_create_pool fail...");
        return -1;
    }

    void *p1 = mempool.ngx_palloc(128); // 从小块内存池分配的
    if(p1 == nullptr)
    {
        printf("ngx_palloc 128 bytes fail...");
        return -1;
    }

    stData *p2 = (stData*)mempool.ngx_palloc(512); // 从大块内存池分配的
    if(p2 == nullptr)
    {
        printf("ngx_palloc 512 bytes fail...");
        return -1;
    }
    p2->ptr = (char*)(12);  
    strcpy(p2->ptr, "hello world");
    
    ngx_pool_cleanup_s *c1 = mempool.ngx_pool_cleanup_add(sizeof(char*));
    c1->handler = (ngx_pool_cleanup_pt)func1;
    c1->data = p2->ptr;

    ngx_pool_cleanup_s *c2 = mempool.ngx_pool_cleanup_add(sizeof(FILE*));
    c2->handler = (ngx_pool_cleanup_pt)func2;
    c2->data = p2->pfile;

    mempool.ngx_destroy_pool(); // 1.调用所有的预置的清理函数 2.释放大块内存 3.释放小块内存池所有内存

    return 0;
}