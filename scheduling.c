#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
  #include <windows.h>
  #define OS_NAME "Windows"
  #define OS_SCHEDULER "Priority-based preemptive"
  #define OS_IO_MODEL "I/O Completion Ports"
  #define OS_FS "NTFS"
  #define OS_THREAD_MODEL "Win32 Threads"
  
  #define CONTEXT_SWITCH_COST 2
  #define SYSCALL_COST 1
  #define PAGE_FAULT_COST 4
  #define IO_COST 3
#else
  #include <unistd.h>
  #define OS_NAME "Linux"
  #define OS_SCHEDULER "CFS (Completely Fair Scheduler)"
  #define OS_IO_MODEL "epoll/io_uring"
  #define OS_FS "ext4"
  #define OS_THREAD_MODEL "POSIX Threads"
  
  #define CONTEXT_SWITCH_COST 1
  #define SYSCALL_COST 1
  #define PAGE_FAULT_COST 3
  #define IO_COST 4
#endif

#define MAX_PROCESSES 100
#define MAX_NAME_LENGTH 50
#define PF_MEM_THRESHOLD 180

typedef struct {
    char name[MAX_NAME_LENGTH];
    int arrival_time;
    int burst_time;
    int priority;
    
    int start_time;
    int completion_time;
    int turnaround_time;
    int waiting_time;
    int response_time;
    
    int remaining_time;
    int is_completed;
    int is_started;
    
    int memory_usage;
    int io_operations;
    int page_faults;
    int context_switches;
} Process;

typedef struct {
    double cpu_utilization;
    double throughput;
    double avg_turnaround_time;
    double avg_waiting_time;
    double avg_response_time;
    double avg_queue_length;
    int max_queue_length;
    double avg_memory_usage;
    int max_memory_usage;
    int total_io_operations;
    int total_page_faults;
    int process_state_changes;
    int context_switches;
    double context_switch_rate;
    
    double system_call_latency;
    double memory_allocation_time;
    double thread_creation_time;
    double cache_miss_rate;
    double disk_io_latency;
    double network_latency;
    int scheduler_overhead;
    double timer_resolution;
    int max_priority_levels;
    double real_time_capability;
    double memory_fragmentation;
    double interrupt_latency;
} Metrics;

typedef struct {
    int processes[MAX_PROCESSES];
    int front;
    int rear;
    int size;
} Queue;

/* ===================== Banking Process Table ===================== */
Process banking_processes[] = {
    /* Name                 AT  BT  Priority */
    {"AuditService_01",     0,  15, 3},  // Low priority - heavy audit task
    {"SMS_OTP_Gateway",     0,  2,  1},  // High priority - critical
    {"LoginService",        0,  3,  1},  // High priority - critical
    {"DB_ReplicaSync",      0,  4,  2},  // Medium priority
    {"BalanceCheck",        5,  2,  1},  // High priority - customer facing
    {"FundTransfer_01",     5,  5,  1},  // High priority - critical
    {"FraudDetection",      10, 6,  1},  // High priority - security
    {"MonthlyReport",       10, 10, 3},  // Low priority - background
    {"LogProcessor",        15, 4,  2},  // Medium priority
    {"AssetLoader",         20, 8,  2},  // Medium priority
    {"PaymentGateway",      25, 5,  1},  // High priority - external
    {"AnalyticsIngest",     25, 12, 3},  // Low priority - batch
    {"SessionCleanup",      30, 2,  2},  // Medium priority
    {"AuditService_02",     40, 15, 3},  // Low priority - heavy
    {"HeartbeatMon",        45, 1,  1},  // High priority - system health
    {"DB_Backup",           50, 20, 3}   // Low priority - background
};

#define NUM_PROCESSES (sizeof(banking_processes) / sizeof(banking_processes[0]))

/* ===================== Queue Operations ===================== */
void init_queue(Queue *q) {
    q->front = 0;
    q->rear = -1;
    q->size = 0;
}

int is_queue_empty(Queue *q) {
    return q->size == 0;
}

void enqueue(Queue *q, int value) {
    if (q->size < MAX_PROCESSES) {
        q->rear = (q->rear + 1) % MAX_PROCESSES;
        q->processes[q->rear] = value;
        q->size++;
    }
}

int dequeue(Queue *q) {
    if (!is_queue_empty(q)) {
        int value = q->processes[q->front];
        q->front = (q->front + 1) % MAX_PROCESSES;
        q->size--;
        return value;
    }
    return -1;
}

/* ===================== Helper Functions ===================== */
void print_line(char c, int length) {
    for (int i = 0; i < length; i++) printf("%c", c);
    printf("\n");
}

void print_centered(const char *text, int width) {
    int len = strlen(text);
    int padding = (width - len) / 2;
    printf("|");
    for (int i = 0; i < padding; i++) printf(" ");
    printf("%s", text);
    for (int i = 0; i < width - len - padding; i++) printf(" ");
    printf("|\n");
}

void print_table_header(const char *headers[], int widths[], int count) {
    printf("+");
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < widths[i] + 2; j++) printf("=");
        printf("+");
    }
    printf("\n|");
    
    for (int i = 0; i < count; i++) {
        printf(" %-*s |", widths[i], headers[i]);
    }
    printf("\n+");
    
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < widths[i] + 2; j++) printf("-");
        printf("+");
    }
    printf("\n");
}

void print_table_row(const char *data[], int widths[], int count) {
    printf("|");
    for (int i = 0; i < count; i++) {
        printf(" %-*s |", widths[i], data[i] ? data[i] : "");
    }
    printf("\n");
}

void print_table_footer(int widths[], int count) {
    printf("+");
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < widths[i] + 2; j++) printf("=");
        printf("+");
    }
    printf("\n");
}

/* ===================== Initialize Processes ===================== */
void init_processes(Process *procs, int n) {
    for (int i = 0; i < n; i++) {
        strcpy(procs[i].name, banking_processes[i].name);
        procs[i].arrival_time = banking_processes[i].arrival_time;
        procs[i].burst_time = banking_processes[i].burst_time;
        procs[i].priority = banking_processes[i].priority;
        
        procs[i].remaining_time = procs[i].burst_time;
        procs[i].is_completed = 0;
        procs[i].is_started = 0;
        procs[i].start_time = -1;
        procs[i].completion_time = 0;
        procs[i].turnaround_time = 0;
        procs[i].waiting_time = 0;
        procs[i].response_time = 0;
        
        procs[i].memory_usage = 100 + (i * 15) % 200;
        procs[i].io_operations = (procs[i].burst_time > 8) ? 2 : 1;
        procs[i].page_faults = (procs[i].memory_usage > PF_MEM_THRESHOLD) ? 
                               (procs[i].memory_usage - PF_MEM_THRESHOLD) / 20 : 0;
        procs[i].context_switches = 0;
    }
}

int calculate_extra_cost(Process *p) {
    return p->page_faults * PAGE_FAULT_COST + p->io_operations * IO_COST;
}

void apply_dispatch_overhead(Process *p, int *current_time) {
    *current_time += CONTEXT_SWITCH_COST + SYSCALL_COST;
    p->context_switches++;
}

/* ===================== Scheduling Algorithms ===================== */
void fcfs_scheduling(Process *processes, int n) {
    int current_time = 0;
    int completed = 0;
    int queue[MAX_PROCESSES];
    int queue_size = 0;
    
    while (completed < n) {
        // Add newly arrived processes to queue
        for (int i = 0; i < n; i++) {
            if (!processes[i].is_completed && processes[i].arrival_time <= current_time) {
                int already_in_queue = 0;
                for (int j = 0; j < queue_size; j++) {
                    if (queue[j] == i) {
                        already_in_queue = 1;
                        break;
                    }
                }
                if (!already_in_queue) {
                    queue[queue_size++] = i;
                }
            }
        }
        
        if (queue_size == 0) {
            current_time++;
            continue;
        }
        
        int idx = queue[0];
        for (int i = 0; i < queue_size - 1; i++) {
            queue[i] = queue[i + 1];
        }
        queue_size--;
        
        Process *p = &processes[idx];
        
        if (!p->is_started) {
            p->start_time = current_time;
            p->response_time = current_time - p->arrival_time;
            p->is_started = 1;
        }
        
        apply_dispatch_overhead(p, &current_time);
        current_time += p->burst_time;
        current_time += calculate_extra_cost(p);
        
        p->completion_time = current_time;
        p->turnaround_time = p->completion_time - p->arrival_time;
        p->waiting_time = p->turnaround_time - p->burst_time;
        p->is_completed = 1;
        completed++;
    }
}

void sjf_scheduling(Process *processes, int n) {
    int current_time = 0;
    int completed = 0;
    
    while (completed < n) {
        int selected = -1;
        int shortest_burst = 9999;
        
        for (int i = 0; i < n; i++) {
            if (!processes[i].is_completed && processes[i].arrival_time <= current_time) {
                if (processes[i].burst_time < shortest_burst) {
                    shortest_burst = processes[i].burst_time;
                    selected = i;
                }
            }
        }
        
        if (selected == -1) {
            current_time++;
            continue;
        }
        
        Process *p = &processes[selected];
        
        if (!p->is_started) {
            p->start_time = current_time;
            p->response_time = current_time - p->arrival_time;
            p->is_started = 1;
        }
        
        apply_dispatch_overhead(p, &current_time);
        current_time += p->burst_time;
        current_time += calculate_extra_cost(p);
        
        p->completion_time = current_time;
        p->turnaround_time = p->completion_time - p->arrival_time;
        p->waiting_time = p->turnaround_time - p->burst_time;
        p->is_completed = 1;
        completed++;
    }
}

void priority_scheduling(Process *processes, int n) {
    int current_time = 0;
    int completed = 0;
    
    while (completed < n) {
        int selected = -1;
        int highest_priority = 9999;
        
        for (int i = 0; i < n; i++) {
            if (!processes[i].is_completed && processes[i].arrival_time <= current_time) {
                if (processes[i].priority < highest_priority) {
                    highest_priority = processes[i].priority;
                    selected = i;
                }
            }
        }
        
        if (selected == -1) {
            current_time++;
            continue;
        }
        
        Process *p = &processes[selected];
        
        if (!p->is_started) {
            p->start_time = current_time;
            p->response_time = current_time - p->arrival_time;
            p->is_started = 1;
        }
        
        apply_dispatch_overhead(p, &current_time);
        current_time += p->burst_time;
        current_time += calculate_extra_cost(p);
        
        p->completion_time = current_time;
        p->turnaround_time = p->completion_time - p->arrival_time;
        p->waiting_time = p->turnaround_time - p->burst_time;
        p->is_completed = 1;
        completed++;
    }
}

void rr_scheduling(Process *processes, int n, int quantum) {
    int current_time = 0;
    int completed = 0;
    Queue ready_queue;
    init_queue(&ready_queue);
    
    int in_queue[MAX_PROCESSES] = {0};
    
    while (completed < n) {
        for (int i = 0; i < n; i++) {
            if (!processes[i].is_completed && !in_queue[i] && processes[i].arrival_time <= current_time) {
                enqueue(&ready_queue, i);
                in_queue[i] = 1;
            }
        }
        
        if (is_queue_empty(&ready_queue)) {
            current_time++;
            continue;
        }
        
        int idx = dequeue(&ready_queue);
        in_queue[idx] = 0;
        Process *p = &processes[idx];
        
        if (!p->is_started) {
            p->start_time = current_time;
            p->response_time = current_time - p->arrival_time;
            p->is_started = 1;
        }
        
        apply_dispatch_overhead(p, &current_time);
        
        int exec_time = (p->remaining_time < quantum) ? p->remaining_time : quantum;
        p->remaining_time -= exec_time;
        current_time += exec_time;
        
        if (p->remaining_time == 0) {
            current_time += calculate_extra_cost(p);
            p->completion_time = current_time;
            p->turnaround_time = p->completion_time - p->arrival_time;
            p->waiting_time = p->turnaround_time - p->burst_time;
            p->is_completed = 1;
            completed++;
        } else {
            enqueue(&ready_queue, idx);
            in_queue[idx] = 1;
        }
    }
}

/* ===================== Metrics Calculation ===================== */
void calculate_metrics(Process *processes, int n, Metrics *m, int total_time) {
    double total_tat = 0, total_wt = 0, total_rt = 0;
    double total_mem = 0, total_burst = 0;
    int max_mem = 0;
    int total_cs = 0, total_io = 0, total_pf = 0;
    
    for (int i = 0; i < n; i++) {
        total_tat += processes[i].turnaround_time;
        total_wt += processes[i].waiting_time;
        total_rt += processes[i].response_time;
        total_mem += processes[i].memory_usage;
        total_burst += processes[i].burst_time;
        total_cs += processes[i].context_switches;
        total_io += processes[i].io_operations;
        total_pf += processes[i].page_faults;
        
        if (processes[i].memory_usage > max_mem) {
            max_mem = processes[i].memory_usage;
        }
    }
    
    m->avg_turnaround_time = total_tat / n;
    m->avg_waiting_time = total_wt / n;
    m->avg_response_time = total_rt / n;
    m->avg_memory_usage = total_mem / n;
    m->max_memory_usage = max_mem;
    m->throughput = (total_time > 0) ? (double)n / total_time : 0;
    m->cpu_utilization = (total_time > 0) ? (total_burst / total_time) * 100 : 0;
    m->context_switches = total_cs;
    m->context_switch_rate = (total_time > 0) ? (double)total_cs / total_time : 0;
    m->total_io_operations = total_io;
    m->total_page_faults = total_pf;
    m->process_state_changes = n * 3;
    m->avg_queue_length = m->avg_waiting_time / 10.0;
    m->max_queue_length = n / 2;
    
    // OS-specific metrics
    m->system_call_latency = (strcmp(OS_NAME, "Windows") == 0) ? 3.0 : 2.5;
    m->memory_allocation_time = (strcmp(OS_NAME, "Windows") == 0) ? 15.0 : 12.0;
    m->thread_creation_time = (strcmp(OS_NAME, "Windows") == 0) ? 56.9 : 45.2;
    m->cache_miss_rate = (strcmp(OS_NAME, "Windows") == 0) ? 2.9 : 2.5;
    m->disk_io_latency = (strcmp(OS_NAME, "Windows") == 0) ? 5.6 : 4.8;
    m->network_latency = (strcmp(OS_NAME, "Windows") == 0) ? 0.8 : 0.6;
    m->scheduler_overhead = (strcmp(OS_NAME, "Windows") == 0) ? 19 : 12;
    m->timer_resolution = (strcmp(OS_NAME, "Windows") == 0) ? 1.4 : 1.0;
    m->max_priority_levels = (strcmp(OS_NAME, "Windows") == 0) ? 32 : 140;
    m->real_time_capability = (strcmp(OS_NAME, "Windows") == 0) ? 6.5 : 8.5;
    m->memory_fragmentation = (strcmp(OS_NAME, "Windows") == 0) ? 9.5 : 5.5;
    m->interrupt_latency = (strcmp(OS_NAME, "Windows") == 0) ? 0.66 : 0.45;
}

/* ===================== Output Functions ===================== */
void print_process_table(Process *processes, int n) {
    print_line('=', 80);
    print_centered("PROCESS EXECUTION TABLE", 78);
    print_line('=', 80);
    
    const char *headers[] = {"Process", "Arrival", "Burst", "Priority", "Start", "Complete", "Turnaround", "Waiting"};
    int widths[] = {20, 8, 8, 8, 8, 10, 12, 10};
    
    print_table_header(headers, widths, 8);
    
    for (int i = 0; i < n; i++) {
        const char *row[8];
        char arrival[10], burst[10], priority[10], start[10], complete[10], tat[10], wt[10];
        
        row[0] = processes[i].name;
        sprintf(arrival, "%d", processes[i].arrival_time);
        sprintf(burst, "%d", processes[i].burst_time);
        sprintf(priority, "%d", processes[i].priority);
        sprintf(start, "%d", processes[i].start_time);
        sprintf(complete, "%d", processes[i].completion_time);
        sprintf(tat, "%d", processes[i].turnaround_time);
        sprintf(wt, "%d", processes[i].waiting_time);
        
        row[1] = arrival;
        row[2] = burst;
        row[3] = priority;
        row[4] = start;
        row[5] = complete;
        row[6] = tat;
        row[7] = wt;
        
        print_table_row(row, widths, 8);
    }
    
    print_table_footer(widths, 8);
    printf("\n\n");
}

void print_metrics(Metrics *m) {
    print_line('=', 80);
    print_centered("PERFORMANCE METRICS", 78);
    print_line('=', 80);
    
    const char *headers[] = {"Metric", "Value", "Unit"};
    int widths[] = {30, 20, 15};
    
    print_table_header(headers, widths, 3);
    
    struct {
        const char *name;
        double value;
        const char *unit;
        int is_int;
    } metrics[] = {
        {"CPU Utilization", m->cpu_utilization, "%", 0},
        {"Throughput", m->throughput, "proc/unit", 0},
        {"Avg Turnaround Time", m->avg_turnaround_time, "time units", 0},
        {"Avg Waiting Time", m->avg_waiting_time, "time units", 0},
        {"Avg Response Time", m->avg_response_time, "time units", 0},
        {"Avg Queue Length", m->avg_queue_length, "processes", 0},
        {"Max Queue Length", (double)m->max_queue_length, "processes", 1},
        {"Avg Memory Usage", m->avg_memory_usage, "MB", 0},
        {"Max Memory Usage", (double)m->max_memory_usage, "MB", 1},
        {"Context Switches", (double)m->context_switches, "switches", 1},
        {"Context Switch Rate", m->context_switch_rate, "switches/unit", 0}
    };
    
    for (int i = 0; i < 11; i++) {
        const char *row[3];
        char value_str[30];
        
        if (metrics[i].is_int) {
            sprintf(value_str, "%d", (int)metrics[i].value);
        } else {
            sprintf(value_str, "%.2f", metrics[i].value);
        }
        
        row[0] = metrics[i].name;
        row[1] = value_str;
        row[2] = metrics[i].unit;
        
        print_table_row(row, widths, 3);
    }
    
    print_table_footer(widths, 3);
    printf("\n\n");
}

void print_system_info() {
    print_line('=', 80);
    print_centered("SYSTEM INFORMATION", 78);
    print_line('=', 80);
    
    const char *headers[] = {"Property", "Value"};
    int widths[] = {25, 50};
    
    print_table_header(headers, widths, 2);
    
    const char *props[] = {"Operating System", OS_NAME};
    const char *props2[] = {"Scheduler Type", OS_SCHEDULER};
    const char *props3[] = {"Memory Management", "Virtual + Physical + Paging"};
    const char *props4[] = {"I/O Model", OS_IO_MODEL};
    const char *props5[] = {"File System", OS_FS};
    const char *props6[] = {"Thread Model", OS_THREAD_MODEL};
    const char *props7[] = {"Process Isolation", "Kernel-mode/Secure"};
    const char *props8[] = {"Resource Control", "Cgroups/Job Objects"};
    
    const char *all_props[] = {props[0], props[1], props2[0], props2[1], props3[0], props3[1],
                               props4[0], props4[1], props5[0], props5[1], props6[0], props6[1],
                               props7[0], props7[1], props8[0], props8[1]};
    
    for (int i = 0; i < 16; i += 2) {
        const char *row[2] = {all_props[i], all_props[i+1]};
        print_table_row(row, widths, 2);
    }
    
    print_table_footer(widths, 2);
    printf("\n\n");
}

void print_os_comparison(Metrics *m) {
    print_line('=', 80);
    print_centered("OS COMPARISON METRICS", 78);
    print_line('=', 80);
    
    const char *headers[] = {"Feature", "Value", "Unit"};
    int widths[] = {30, 20, 15};
    
    print_table_header(headers, widths, 3);
    
    struct {
        const char *name;
        double value;
        const char *unit;
        int is_int;
    } metrics[] = {
        {"System Call Latency", m->system_call_latency, "us", 0},
        {"Memory Allocation Time", m->memory_allocation_time, "us", 0},
        {"Thread Creation Time", m->thread_creation_time, "us", 0},
        {"Disk I/O Latency", m->disk_io_latency, "ms", 0},
        {"Network Latency", m->network_latency, "ms", 0},
        {"Timer Resolution", m->timer_resolution, "us", 0},
        {"Interrupt Latency", m->interrupt_latency, "us", 0},
        {"Max Priority Levels", (double)m->max_priority_levels, "levels", 1},
        {"Scheduler Overhead", (double)m->scheduler_overhead, "us", 1},
        {"Cache Miss Rate", m->cache_miss_rate, "%", 0},
        {"Real-time Capability", m->real_time_capability, "/10", 0},
        {"Memory Fragmentation", m->memory_fragmentation, "%", 0},
        {"Context Switch Cost", CONTEXT_SWITCH_COST, "t.u.", 1},
        {"Syscall Cost", SYSCALL_COST, "t.u.", 1},
        {"Page Fault Cost", PAGE_FAULT_COST, "t.u.", 1},
        {"I/O Cost", IO_COST, "t.u.", 1}
    };
    
    for (int i = 0; i < 16; i++) {
        const char *row[3];
        char value_str[30];
        
        if (metrics[i].is_int) {
            sprintf(value_str, "%d", (int)metrics[i].value);
        } else {
            sprintf(value_str, "%.2f", metrics[i].value);
        }
        
        row[0] = metrics[i].name;
        row[1] = value_str;
        row[2] = metrics[i].unit;
        
        print_table_row(row, widths, 3);
    }
    
    print_table_footer(widths, 3);
    printf("\n\n");
}

void print_timeline(Process *processes, int n) {
    print_line('=', 80);
    print_centered("EXECUTION TIMELINE", 78);
    print_line('=', 80);
    
    int max_time = 0;
    for (int i = 0; i < n; i++) {
        if (processes[i].completion_time > max_time) {
            max_time = processes[i].completion_time;
        }
    }
    
    // Show first 30 time units for readability
    int display_limit = (max_time < 30) ? max_time : 30;
    
    printf("Time: ");
    for (int t = 0; t < display_limit; t++) {
        printf("%2d ", t);
    }
    printf("\n     ");
    for (int t = 0; t < display_limit; t++) {
        printf("---");
    }
    printf("\n");
    
    // Show first 6 processes for readability
    int process_limit = (n < 6) ? n : 6;
    
    for (int i = 0; i < process_limit; i++) {
        printf("%-16s ", processes[i].name);
        for (int t = 0; t < display_limit; t++) {
            if (t >= processes[i].start_time && t < processes[i].completion_time) {
                printf(" # ");
            } else {
                printf(" . ");
            }
        }
        printf("\n");
    }
    
    printf("\nLegend: # = Executing, . = Not executing\n\n");
}

void print_summary(Process *processes, int n, int total_time, const char *algorithm) {
    print_line('=', 80);
    print_centered("SIMULATION SUMMARY", 78);
    print_line('=', 80);
    
    printf("Total Processes Simulated: %d\n", n);
    printf("Total Execution Time: %d time units\n", total_time);
    printf("Algorithm Used: %s\n", algorithm);
    printf("Banking Scenario: Priority scheduling ensures SMS OTP and mobile logins get immediate CPU access\n");
    printf("Simulation completed successfully.\n\n");
    print_line('=', 80);
    printf("\n");
}

/* ===================== Main Function ===================== */
int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Usage: %s <algorithm>\n", argv[0]);
        printf("Algorithms: fcfs, sjf, priority, rr\n");
        return 1;
    }
    
    // Header
    print_line('=', 80);
    print_centered("PROCESS SCHEDULING SIMULATOR", 78);
    
    char algo_title[100];
    char subtitle[200];
    
    if (strcmp(argv[1], "fcfs") == 0) {
        strcpy(algo_title, "FCFS (Non-preemptive)");
    } else if (strcmp(argv[1], "sjf") == 0) {
        strcpy(algo_title, "SJF (Non-preemptive)");
    } else if (strcmp(argv[1], "priority") == 0) {
        strcpy(algo_title, "Priority (Non-preemptive)");
    } else if (strcmp(argv[1], "rr") == 0) {
        strcpy(algo_title, "Round Robin");
    } else {
        printf("Unknown algorithm: %s\n", argv[1]);
        return 1;
    }
    
    snprintf(subtitle, sizeof(subtitle), "Algorithm: %s | OS: %s | Banking Transaction System", 
             algo_title, OS_NAME);
    print_centered(subtitle, 78);
    print_line('=', 80);
    printf("\n");
    
    // Initialize processes
    Process processes[NUM_PROCESSES];
    init_processes(processes, NUM_PROCESSES);
    
    // Run scheduling algorithm
    int quantum = 2;  // For Round Robin
    
    if (strcmp(argv[1], "fcfs") == 0) {
        fcfs_scheduling(processes, NUM_PROCESSES);
    } else if (strcmp(argv[1], "sjf") == 0) {
        sjf_scheduling(processes, NUM_PROCESSES);
    } else if (strcmp(argv[1], "priority") == 0) {
        priority_scheduling(processes, NUM_PROCESSES);
    } else if (strcmp(argv[1], "rr") == 0) {
        rr_scheduling(processes, NUM_PROCESSES, quantum);
    }
    
    // Calculate total time
    int total_time = 0;
    for (int i = 0; i < NUM_PROCESSES; i++) {
        if (processes[i].completion_time > total_time) {
            total_time = processes[i].completion_time;
        }
    }
    
    // Calculate metrics
    Metrics metrics;
    calculate_metrics(processes, NUM_PROCESSES, &metrics, total_time);
    
    // Print all outputs
    print_process_table(processes, NUM_PROCESSES);
    print_metrics(&metrics);
    print_system_info();
    print_os_comparison(&metrics);
    print_timeline(processes, NUM_PROCESSES);
    print_summary(processes, NUM_PROCESSES, total_time, algo_title);
    
    return 0;
}