/*
 * BIMU3026 Operating Systems - PA2 template
 * VMSim: a demand-paging virtual memory simulator.
 *
 * Rename this file to vmsim.c. Implement every function marked TODO,
 * following the PA2 sheet. Do not change the given code, the data
 * structures, or the function names and parameters (the in-lab
 * verification uses this same structure). You may add helper functions.
 *
 * Build: gcc -Wall -O2 vmsim.c -o vmsim
 * Run:   vmsim <frames> <tlb-size> <FIFO|LRU|CLOCK> [trace-file]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_SIZE     256
#define NUM_PIDS      16
#define OUTER_ENTRIES 16
#define INNER_ENTRIES 16
#define MAX_FRAMES    256
#define MAX_TLB       32
#define MAX_LINE      1024

enum { POLICY_FIFO, POLICY_LRU, POLICY_CLOCK };

typedef struct {
    int valid;          /* 1 if the page is in a frame         */
    int dirty;          /* 1 if the page was written since load */
    int frame;          /* frame number (valid only if valid)   */
} PTE;

typedef struct {
    PTE entry[INNER_ENTRIES];
} InnerTable;

typedef struct {
    int used;           /* 1 if the frame holds a page          */
    int pid;            /* owner of the page in this frame      */
    int vpn;
    long load_tick;     /* tick when the page was loaded (FIFO) */
    long last_used;     /* tick of the last access (LRU)        */
    int ref;            /* reference bit (CLOCK)                */
} Frame;

typedef struct {
    int valid;
    int pid;
    int vpn;
    int frame;
    long last_used;     /* tick of the last use of this slot    */
} TLBEntry;

typedef struct {
    int evicted;        /* 1 if a page was evicted for this fault */
    int ev_pid;         /* evicted page: process id               */
    int ev_vpn;         /* evicted page: virtual page number      */
    int writeback;      /* 1 if the evicted page was dirty        */
} FaultInfo;

/* ---------------------------------------------------------------- state */
unsigned char backing[NUM_PIDS][256][PAGE_SIZE];   /* backing store        */
InnerTable *outer_table[NUM_PIDS][OUTER_ENTRIES];  /* outer tables         */
unsigned char *memory;          /* physical memory: num_frames * PAGE_SIZE */
Frame *frames;                  /* frame table: num_frames entries         */
TLBEntry tlb[MAX_TLB];          /* TLB: tlb_size slots are used            */
int num_frames;
int tlb_size;
int policy;                     /* POLICY_FIFO, POLICY_LRU or POLICY_CLOCK */
int clock_hand;                 /* CLOCK hand, starts at frame 0           */
long tick;                      /* increased at the start of every R/W     */

long st_accesses, st_tlb_hits, st_pt_hits, st_faults;
long st_evictions, st_writebacks, st_pt_pages;

/* ------------------------------------------------------- backing store */
void init_backing(void)
{
    int pid, vpn, off;
    for (pid = 0; pid < NUM_PIDS; pid++)
        for (vpn = 0; vpn < 256; vpn++)
            for (off = 0; off < PAGE_SIZE; off++)
                backing[pid][vpn][off] =
                    (unsigned char)((17 * pid + 3 * vpn + off) % 256);
}

/* --------------------------------------------------------- page tables */
/*
 * Return a pointer to the PTE of (pid, vpn). If the inner table does not
 * exist: when create != 0, allocate it (all PTEs invalid), store it in
 * outer_table and count it in st_pt_pages; when create == 0, return NULL.
 */
PTE *get_pte(int pid, int vpn, int create)
{   
    int outer_index= (vpn>>4) & 0xF;
    int inner_index= vpn & 0xF;
    InnerTable *inn_table = outer_table[pid][outer_index];
 
    if(inn_table ==NULL){
        if(!create){
            return NULL;

        }

        inn_table = (InnerTable *)calloc(1,sizeof(InnerTable));
        
        if(inn_table == NULL){
            fprintf(stderr,"Error !! : out of memory\n");
            exit(1);

        }

        outer_table[pid][outer_index] = inn_table;
        st_pt_pages++;

    }
    return &inn_table->entry[inner_index];
}

/* ----------------------------------------------------------------- TLB */
/* Return the slot that holds (pid, vpn), or -1 if there is none. */
int tlb_lookup(int pid, int vpn)
{   
    int i;
    for(i=0;i<tlb_size;i++){
        if(tlb[i].valid && tlb[i].pid == pid && tlb[i].vpn == vpn){
            return i;
        }
    }
    return -1;
}

/*
 * Insert (pid, vpn, frame) into the lowest-numbered free slot, or replace
 * the slot with the smallest last_used. The slot's last_used becomes tick.
 */
void tlb_insert(int pid, int vpn, int frame)

{
    int i, slot = -1;
    for (i = 0; i < tlb_size; i++) {
        if (!tlb[i].valid) {
            slot = i;               
            break;
        }
    }
    if (slot < 0) {
        slot=0;
        
        for (i = 1; i < tlb_size; i++) {
            if (tlb[i].last_used < tlb[slot].last_used) {
                slot = i;
            }
        }
    }
    tlb[slot].valid = 1;
    tlb[slot].pid = pid;
    tlb[slot].vpn = vpn;
    tlb[slot].frame = frame;
    tlb[slot].last_used = tick;
}

/* Invalidate the slot that holds (pid, vpn), if there is one. */
void tlb_remove(int pid, int vpn)
{
    int slot = tlb_lookup(pid, vpn);
    if (slot >= 0) {
        tlb[slot].valid = 0;
    }
}

/* -------------------------------------------------------------- frames */
/* Return the lowest-numbered free frame, or -1 if every frame is used. */
int find_free_frame(void)
{
    int i;
    for (i = 0; i < num_frames; i++) {
        if (!frames[i].used) {
            return i;
        }
    }
    return -1;
}

/*
 * Return the victim frame of the current policy (FIFO, LRU or CLOCK).
 * Called only when every frame is in use. For CLOCK it clears reference
 * bits and moves clock_hand as described in the sheet. It does not evict
 * the page (the caller does that with evict_frame).
 */
int choose_victim(void)
{
    int i, victim = 0;
    if (policy == POLICY_CLOCK) {
        while (frames[clock_hand].ref) {
            frames[clock_hand].ref = 0;
            clock_hand = (clock_hand + 1) % num_frames;
        }
        victim = clock_hand;
        clock_hand = (clock_hand + 1) % num_frames;
        return victim;}
        
    for (i = 1; i < num_frames; i++) {
        if (policy == POLICY_FIFO) {
            if (frames[i].load_tick < frames[victim].load_tick) {
                victim = i;
            }
        } else if (policy == POLICY_LRU) {
            if (frames[i].last_used < frames[victim].last_used) {
                victim = i;
            }
        }
    }
    return victim;
}

/*
 * Evict the page in frame f: write it back if its PTE is dirty (count it
 * in st_writebacks), make the PTE invalid and clean, remove its TLB entry,
 * set frames[f].used = 0, count it in st_evictions, and fill *info
 * (evicted = 1, ev_pid, ev_vpn, writeback).
 */
void evict_frame(int f, FaultInfo *info)
{
    int pid = frames[f].pid;
    int vpn = frames[f].vpn;
    PTE *pte = get_pte(pid, vpn, 0);
    if (pte == NULL) {
        fprintf(stderr, "Error: evict_frame: PTE not found for pid=%d vpn=0x%02X\n", pid, vpn);
        exit(1);
    }
    info->evicted = 1;
    info->ev_pid = pid;
    info->ev_vpn = vpn;
    info->writeback = 0;
    if (pte->dirty) {
        memcpy(backing[pid][vpn], memory + (size_t)f * PAGE_SIZE, PAGE_SIZE);
        st_writebacks++;
        info->writeback = 1;
        
    } 
    pte->valid = 0;
    pte->dirty = 0;

    tlb_remove(pid, vpn);
    frames[f].used = 0;
    st_evictions++;
}

/*
 * Copy page (pid, vpn) from the backing store into frame f. Its PTE
 * (created with get_pte(pid, vpn, 1) if needed) becomes valid, clean,
 * with frame f. Set frames[f]: used = 1, pid, vpn,
 * load_tick = last_used = tick, ref = 0.
 */
void load_page(int pid, int vpn, int f)
{   
    char *src = (char *)backing[pid][vpn];
    char *target = (char *)(memory + f * PAGE_SIZE);
    memcpy(target, src, PAGE_SIZE);
    get_pte(pid, vpn, 1)->valid = 1;
    get_pte(pid, vpn, 1)->dirty = 0;
    get_pte(pid, vpn, 1)->frame = f;
    frames[f].used = 1;
    frames[f].pid = pid;
    frames[f].vpn = vpn;
    frames[f].load_tick = frames[f].last_used = tick;
    frames[f].ref = 0;
}

/*
 * Serve a page fault of (pid, vpn): count it in st_faults, set
 * info->evicted = 0, take the lowest free frame or else choose a victim
 * and evict it (evict_frame fills *info), load the page, and return the
 * frame that now holds it. The TLB is not updated here (do_access does it).
 */
int handle_page_fault(int pid, int vpn, FaultInfo *info)
{
    info->evicted = 0;
    info->writeback = 0;
    st_faults++;

    int f = find_free_frame();
    if (f < 0) {
        f = choose_victim();
        evict_frame(f, info);
    }
    load_page(pid, vpn, f);
    return f;
}

/* -------------------------------------------------------------- access */
/*
 * Process one valid R or W command (op is 'R' or 'W'; value is used only
 * for 'W'): all five steps of "Processing a Memory Access" in the sheet.
 * It increases tick and counts st_accesses, st_tlb_hits and st_pt_hits
 * (faults, evictions, write-backs and pt_pages are counted by the
 * functions above), calls handle_page_fault on a fault, inserts into the
 * TLB after a PT-HIT or FAULT, and prints the access line.
 */
void do_access(char op, int pid, int va, int value)
{   
    int vpn = (va >> 8) & 0xFF;
    int offset = va & 0xFF;
    int slot = tlb_lookup(pid, vpn);
    int f, pa, val;
    int event; 
    PTE *pte;
    FaultInfo info; 

    
    info.evicted = 0;
    info.writeback = 0;

    tick++;
    st_accesses++;

    if (slot >= 0) {
        st_tlb_hits++;
        event = 0;
        f = tlb[slot].frame;
    } else {
        pte = get_pte(pid, vpn, 1);
        if (pte->valid) {
            st_pt_hits++;
            event = 1;
            f = pte->frame;
        } else {
            event = 2;
            f = handle_page_fault(pid, vpn, &info);
        }
        tlb_insert(pid, vpn, f);
        slot = tlb_lookup(pid, vpn);
    }

    frames[f].last_used = tick;
    frames[f].ref = 1;
    tlb[slot].last_used = tick;
    pa = f * PAGE_SIZE + offset;

    if (op == 'W') {
        memory[pa] = (unsigned char)value;
        get_pte(pid, vpn, 1)->dirty = 1; 
        val = value;
    } else {
        val = memory[pa];
    }

    printf("%c pid=%d va=0x%04X pa=0x%04X val=%d ", op, pid, va, pa, val);

    if(event == 0)
        printf("TLB-HIT\n");
    else if (event == 1)
        printf("PT-HIT\n");
    else if (!info.evicted)
        printf("FAULT\n");
    else
        printf("FAULT evict=%d:0x%02X%s\n", info.ev_pid, info.ev_vpn,
               info.writeback ? " writeback" : "");
}

/* --------------------------------------------------------------- dumps */
/* PT <pid>: print the page table as specified in the sheet. */
void dump_page_table(int pid)
{
    int o, i, tables = 0;

    
    for (o = 0; o < OUTER_ENTRIES; o++) {
        if (outer_table[pid][o] != NULL)
            tables++;
    }
    printf("PT pid=%d tables=%d\n", pid, tables);

    
    for (o = 0; o < OUTER_ENTRIES; o++) {
        InnerTable *t = outer_table[pid][o];
        if (t == NULL)
            continue;
        for (i = 0; i < INNER_ENTRIES; i++) {
            if (t->entry[i].valid) {
                printf("  vpn=0x%02X frame=%d%s\n", (o << 4) | i,
                       t->entry[i].frame,
                       t->entry[i].dirty ? " dirty" : "");
            }
        }
    }
}

/* TLB: print the valid TLB slots as specified in the sheet. */
void dump_tlb(void)
{
    int i;

    printf("TLB\n");
    for (i = 0; i < tlb_size; i++) {
        if (tlb[i].valid) {
            printf("  slot=%d pid=%d vpn=0x%02X frame=%d\n",
                   i, tlb[i].pid, tlb[i].vpn, tlb[i].frame);
        }
    }
}

/* FRAMES: print every frame as specified in the sheet. */
void dump_frames(void)
{
    int f;

    printf("FRAMES\n");
    for (f = 0; f < num_frames; f++) {
        if (frames[f].used)
            printf("  frame=%d pid=%d vpn=0x%02X\n",
                   f, frames[f].pid, frames[f].vpn);
        else
            printf("  frame=%d free\n", f);
    }
}

/* Free every inner page table (and set the outer entries to NULL). */
void free_page_tables(void)
{
    int pid, o;

    for (pid = 0; pid < NUM_PIDS; pid++) {
        for (o = 0; o < OUTER_ENTRIES; o++) {
            free(outer_table[pid][o]);   /* free(NULL) is safe */
            outer_table[pid][o] = NULL;
        }
    }
}

/* ===================== Given code: do not change below ================ */

/* Decimal number with 1..3 digits in [low, high]; -1 if invalid. */
int parse_decimal(const char *s, int low, int high)
{
    int i, value = 0;
    if (s == NULL || s[0] == '\0' || strlen(s) > 3)
        return -1;
    for (i = 0; s[i] != '\0'; i++) {
        if (s[i] < '0' || s[i] > '9')
            return -1;
        value = value * 10 + (s[i] - '0');
    }
    return (value >= low && value <= high) ? value : -1;
}

/* "0x" or "0X" followed by 1..4 hexadecimal digits; -1 if invalid. */
int parse_address(const char *s)
{
    int i, value = 0;
    size_t len = strlen(s);
    if (len < 3 || len > 6 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X'))
        return -1;
    for (i = 2; s[i] != '\0'; i++) {
        char c = s[i];
        int digit;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        else
            return -1;
        value = value * 16 + digit;
    }
    return value;
}

/* Execute one trace line. Returns 0 if the line is invalid. */
int execute_line(char *line)
{
    char *tok[6];
    int n = 0, pid, va, value;
    char *t = strtok(line, " \t\r\n");

    while (t != NULL && n < 6) {
        tok[n++] = t;
        t = strtok(NULL, " \t\r\n");
    }
    if (n == 0 || tok[0][0] == '#')
        return 1;

    if (strcmp(tok[0], "R") == 0 && n == 3) {
        pid = parse_decimal(tok[1], 0, NUM_PIDS - 1);
        va = parse_address(tok[2]);
        if (pid < 0 || va < 0)
            return 0;
        do_access('R', pid, va, 0);
        return 1;
    }
    if (strcmp(tok[0], "W") == 0 && n == 4) {
        pid = parse_decimal(tok[1], 0, NUM_PIDS - 1);
        va = parse_address(tok[2]);
        value = parse_decimal(tok[3], 0, 255);
        if (pid < 0 || va < 0 || value < 0)
            return 0;
        do_access('W', pid, va, value);
        return 1;
    }
    if (strcmp(tok[0], "PT") == 0 && n == 2) {
        pid = parse_decimal(tok[1], 0, NUM_PIDS - 1);
        if (pid < 0)
            return 0;
        dump_page_table(pid);
        return 1;
    }
    if (strcmp(tok[0], "TLB") == 0 && n == 1) {
        dump_tlb();
        return 1;
    }
    if (strcmp(tok[0], "FRAMES") == 0 && n == 1) {
        dump_frames();
        return 1;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    FILE *in = stdin;
    char line[MAX_LINE];
    int line_no = 0;

    if (argc != 4 && argc != 5) {
        fprintf(stderr, "Usage: vmsim <frames> <tlb-size> <FIFO|LRU|CLOCK> [trace-file]\n");
        return 1;
    }
    num_frames = parse_decimal(argv[1], 1, MAX_FRAMES);
    tlb_size = parse_decimal(argv[2], 1, MAX_TLB);
    if (strcmp(argv[3], "FIFO") == 0)
        policy = POLICY_FIFO;
    else if (strcmp(argv[3], "LRU") == 0)
        policy = POLICY_LRU;
    else if (strcmp(argv[3], "CLOCK") == 0)
        policy = POLICY_CLOCK;
    else
        policy = -1;
    if (num_frames < 0 || tlb_size < 0 || policy < 0) {
        fprintf(stderr, "Error: invalid arguments\n");
        return 1;
    }
    if (argc == 5) {
        in = fopen(argv[4], "r");
        if (in == NULL) {
            fprintf(stderr, "Error: cannot open trace file\n");
            return 1;
        }
    }

    memory = (unsigned char *)calloc((size_t)num_frames, PAGE_SIZE);
    frames = (Frame *)calloc((size_t)num_frames, sizeof(Frame));
    if (memory == NULL || frames == NULL) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }
    init_backing();

    while (fgets(line, sizeof line, in) != NULL) {
        line_no++;
        if (!execute_line(line))
            printf("Error: invalid command at line %d\n", line_no);
    }
    printf("STATS accesses=%ld tlb_hits=%ld pt_hits=%ld faults=%ld "
           "evictions=%ld writebacks=%ld pt_pages=%ld\n",
           st_accesses, st_tlb_hits, st_pt_hits, st_faults, st_evictions,
           st_writebacks, st_pt_pages);

    if (in != stdin)
        fclose(in);
    free_page_tables();
    free(frames);
    free(memory);
    return 0;
}
