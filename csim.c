#include "cachelab.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <getopt.h>

//定义cache的数据结构
typedef struct{
    int valid;
    unsigned long long tag;
    unsigned long long lru;
}CacheLine;

typedef struct{
    CacheLine *lines;
}CacheSet;

typedef struct{
    CacheSet *sets;
}Cache;

typedef struct{
    int s;
    int E;
    int b;
    int verbose;
    char *trace_file;   //trace文件路径
}Args;

//统计结构
typedef struct {
    int hits;
    int misses;
    int evictions;
    unsigned long long clock;
} Stats;

//初始化
void init_cache(Cache *cache, int s, int E) {
    int S = 1 << s;
    // 分配 Set 数组
    cache->sets = malloc(S * sizeof(CacheSet));
    if (cache->sets == NULL) {
        fprintf(stderr, "Memory allocation failed\n");
        exit(1);
    }
    // 为每个 Set 分配 Cache Line
    for (int i = 0; i < S; i++) {
        cache->sets[i].lines =
            malloc(E * sizeof(CacheLine));

        if (cache->sets[i].lines == NULL) {
            fprintf(stderr, "Memory allocation failed\n");
            exit(1);
        }
    // 初始化 Cache Line
        for (int j = 0; j < E; j++) {
            cache->sets[i].lines[j].valid = 0;
            cache->sets[i].lines[j].tag = 0;
            cache->sets[i].lines[j].lru = 0;
        }
    }
}

void free_cache(Cache *cache, int s) {
    int S = 1 << s;
    for (int i = 0; i < S; i++) {
        free(cache->sets[i].lines);
    }
    free(cache->sets);
}

void print_usage(char *name) {
    printf("Usage: %s [-hv] -s <s> -E <E> -b <b> -t <tracefile>\n",
           name);
}

//命令行参数解析函数
void parse_args(int argc,char *argv[],Args *args){
    args->s=-1;
    args->E=-1;
    args->b=-1;
    args->verbose=0;
    args->trace_file=NULL;

    int opt;
    while((opt = getopt(argc,argv,"s:E:b:t:vh")) != -1){
        switch(opt){
            case 's':
            args->s=atoi(optarg);
            break;
            case 'E':
            args->E=atoi(optarg);
            break;
            case 'b':
            args->b=atoi(optarg);
            break;
            case 't':
            args->trace_file=optarg;
            break;
            case 'v':
            args->verbose=1;
            break;
            case 'h':
            print_usage(argv[0]);
            exit(0);
            default:
            print_usage(argv[0]);
            exit(EXIT_FAILURE);

        }
    }
    if(args->s < 0 || args->s >= 31 || args->E <= 0 || args->b < 0 || args->b >= 64 || args->b + args->s >= 64 || args->trace_file == NULL){
        fprintf(stderr,"Invalid or missing arguments\n");
        print_usage(argv[0]);
        exit(EXIT_FAILURE);
    }

}

//访问缓存
void access_cache(Cache *cache,const Args *args,Stats *stats,unsigned long long address){
    unsigned long long set_index = (address >> args->b) & ((1ULL << args->s)-1);
    unsigned long long tag = address >> (args->s+args->b);
    CacheLine *lines = cache->sets[set_index].lines;
    stats->clock++;
    //情况一:命中
    for(int i=0;i<args->E;i++){
        if(lines[i].valid && lines[i].tag == tag){
            stats->hits++;
            lines[i].lru = stats->clock;//记录第i条缓存行最近一次被访问的时间编号
            if(args->verbose){
                printf(" hit");
            }
            return;
        }
    }
    //没有hit,则miss
    stats->misses++;
    if(args->verbose){
        printf(" miss");
    }
    //情况二:没有命中，但是组里有空行
    for (int i = 0; i < args->E; i++) {
        if (!lines[i].valid) {
            lines[i].valid = 1;
            lines[i].tag = tag;
            lines[i].lru = stats->clock;
            return;
        }
    }
    //情况三:组已满，使用LRU替换
    int victim = 0;
    for(int i=1;i<args->E;i++){
        if(lines[i].lru < lines[victim].lru){
            victim = i;
        }
    }

    stats->evictions++;
    if(args->verbose){
        printf(" eviction");
    }

    lines[victim].tag = tag;
    lines[victim].lru = stats->clock;

}

//添加读取函数
int replay_trace(Cache *cache, const Args *args, Stats *stats){
    FILE *fp = fopen(args->trace_file,"r");

    if(fp == NULL){
        perror(args->trace_file);
        return -1;
    }
    char op;
    unsigned long long address;
    int size;

    while(fscanf(fp," %c %llx,%d",&op, &address, &size) == 3){
        if(op == 'I')
        continue;
        if(args->verbose){
            printf("%c %llx,%d", op, address, size);
        }
        switch(op){
            case 'L':
            case 'S':
            access_cache(cache, args, stats, address);
            break;
            case 'M':
            access_cache(cache, args, stats, address);
            access_cache(cache, args, stats, address);
            break;
        }
        if(args->verbose){
            printf(" \n");
        }
    }
    if (ferror(fp)) {
        fprintf(stderr, "Error reading trace file\n");
        fclose(fp);
        return -1;
    }

    fclose(fp);
    return 0;

}

int main(int argc, char *argv[])
{
    Args args;
    parse_args(argc,argv,&args);
    Cache cache;
    init_cache(&cache, args.s, args.E);
    Stats stats = {0};
    if(replay_trace(&cache,&args,&stats) != 0){
        free_cache(&cache, args.s);
        return EXIT_FAILURE;

    }
    free_cache(&cache, args.s);
    printSummary(stats.hits, stats.misses, stats.evictions);
    return 0;
}
