#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/time.h>
#include <time.h>
#include <stdarg.h>

// ==================== BANKING IPC USING PIPES (Linux) ====================

// Global mutex for console output
pthread_mutex_t console_mutex = PTHREAD_MUTEX_INITIALIZER;

typedef struct {
    int branch_id;
    int transaction_id;
    char account_number[20];
    double amount;
    char transaction_type[10];  // DEPOSIT, WITHDRAW, TRANSFER
    char timestamp[30];
} Transaction;

typedef struct {
    int response_id;
    int transaction_id;
    int branch_id;
    char status[15];  // APPROVED, DENIED, PENDING
    double new_balance;
    char message[200];
    char timestamp[30];
} BankResponse;

// Safe print function (thread-safe)
void safe_printf(const char *format, ...) {
    pthread_mutex_lock(&console_mutex);
    
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    
    pthread_mutex_unlock(&console_mutex);
}

// Linux sleep function (milliseconds)
void sleep_ms(int ms) {
    usleep(ms * 1000);
}

// Get current timestamp (Linux compatible)
void get_timestamp(char *buffer, size_t size) {
    time_t rawtime;
    struct tm *timeinfo;
    time(&rawtime);
    timeinfo = localtime(&rawtime);
    strftime(buffer, size, "%H:%M:%S", timeinfo);
}

// Linux high-resolution timing
double get_time_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
}

// Generate random transaction
Transaction generate_transaction(int branch_id, int transaction_id) {
    Transaction t;
    t.branch_id = branch_id;
    t.transaction_id = transaction_id;
    
    // Generate random account (simplified)
    sprintf(t.account_number, "ACC-%04d", 1000 + (rand() % 9000));
    
    // Random transaction type
    int type = rand() % 3;
    if (type == 0) strcpy(t.transaction_type, "DEPOSIT");
    else if (type == 1) strcpy(t.transaction_type, "WITHDRAW");
    else strcpy(t.transaction_type, "TRANSFER");
    
    // Random amount between $10 and $5000
    t.amount = (double)(10 + (rand() % 4990)) + (rand() % 100) / 100.0;
    
    get_timestamp(t.timestamp, sizeof(t.timestamp));
    return t;
}

// Process transaction (simulate bank server logic)
BankResponse process_transaction(Transaction *t, double *account_balances, int num_accounts) {
    BankResponse resp;
    resp.response_id = rand() % 10000;
    resp.transaction_id = t->transaction_id;
    resp.branch_id = t->branch_id;
    strcpy(resp.timestamp, t->timestamp);
    
    // Simulate account lookup (simplified)
    int account_idx = (atoi(t->account_number + 4) % num_accounts);
    double current = account_balances[account_idx];
    double new_balance = current;
    
    // Process based on transaction type
    if (strcmp(t->transaction_type, "DEPOSIT") == 0) {
        new_balance = current + t->amount;
        strcpy(resp.status, "APPROVED");
        sprintf(resp.message, "Deposit $%.2f approved", t->amount);
    }
    else if (strcmp(t->transaction_type, "WITHDRAW") == 0) {
        if (current >= t->amount) {
            new_balance = current - t->amount;
            strcpy(resp.status, "APPROVED");
            sprintf(resp.message, "Withdrawal $%.2f approved", t->amount);
        } else {
            strcpy(resp.status, "DENIED");
            sprintf(resp.message, "Insufficient funds (available: $%.2f)", current);
            new_balance = current;
        }
    }
    else if (strcmp(t->transaction_type, "TRANSFER") == 0) {
        if (current >= t->amount) {
            new_balance = current - t->amount;
            strcpy(resp.status, "APPROVED");
            sprintf(resp.message, "Transfer $%.2f to another account", t->amount);
        } else {
            strcpy(resp.status, "DENIED");
            sprintf(resp.message, "Transfer failed - insufficient funds");
            new_balance = current;
        }
    }
    
    // Update balance
    account_balances[account_idx] = new_balance;
    resp.new_balance = new_balance;
    
    return resp;
}

// ==================== PIPE STRUCTURE (Linux) ====================
typedef struct {
    int read_fd;
    int write_fd;
} PipeHandle;

// Create a pipe (Linux) - FIXED: renamed parameter to avoid conflict
int create_pipe_handle(PipeHandle *ph) {
    int pipefd[2];
    if (pipe(pipefd) == -1) {
        return 0;
    }
    ph->read_fd = pipefd[0];
    ph->write_fd = pipefd[1];
    return 1;
}

// Write to pipe (Linux)
int write_pipe(PipeHandle *ph, void *data, int size) {
    return write(ph->write_fd, data, size) == size;
}

// Read from pipe (Linux)
int read_pipe(PipeHandle *ph, void *buffer, int size) {
    return read(ph->read_fd, buffer, size) == size;
}

// Close pipe handles
void close_pipe(PipeHandle *ph) {
    close(ph->read_fd);
    close(ph->write_fd);
}

// ==================== THREAD DATA ====================
typedef struct {
    int branch_id;
    int num_transactions;
    PipeHandle *write_pipe;
    int approved_count;
    double total_amount;
} BranchThreadData;

typedef struct {
    PipeHandle *read_pipe;
    int num_branches;
    int total_transactions;
    int approved_transactions;
    int denied_transactions;
    double total_amount;
    double *account_balances;
    int num_accounts;
    double start_time;
} CentralServerData;

// ==================== BANK BRANCH THREAD ====================
void* bank_branch_thread(void *arg) {
    BranchThreadData *data = (BranchThreadData*)arg;
    
    safe_printf("[Branch %d] OPEN for business\n", data->branch_id);
    
    data->approved_count = 0;
    data->total_amount = 0;
    
    for (int i = 0; i < data->num_transactions; i++) {
        sleep_ms(800 + (rand() % 400));  // Random interval between transactions
        
        // Generate transaction
        Transaction t = generate_transaction(data->branch_id, i + 1);
        
        double start_ms = get_time_ms();
        safe_printf("[START] Branch %d: %s of $%.2f for %s at %.0f ms\n", 
               data->branch_id, t.transaction_type, t.amount, t.account_number, start_ms);
        
        // Send transaction through pipe to central server
        write_pipe(data->write_pipe, &t, sizeof(Transaction));
        
        double finish_ms = get_time_ms();
        safe_printf("[FINISH] Branch %d sent transaction %d at %.0f ms\n", 
               data->branch_id, i + 1, finish_ms);
    }
    
    safe_printf("[Branch %d] CLOSED for business. Sent %d transactions\n", 
           data->branch_id, data->num_transactions);
    
    return NULL;
}

// ==================== CENTRAL BANK SERVER THREAD ====================
void* central_server_thread(void *arg) {
    CentralServerData *data = (CentralServerData*)arg;
    
    safe_printf("\n[CENTRAL BANK SERVER] ONLINE - Processing transactions...\n");
    safe_printf("[CENTRAL BANK SERVER] Waiting for %d branches...\n\n", data->num_branches);
    
    Transaction trans;
    BankResponse resp;
    int total_processed = 0;
    int expected_transactions = data->num_branches * data->total_transactions;
    
    // Create log file
    FILE *log = fopen("bank_transactions.log", "w");
    fprintf(log, "CENTRAL BANK - TRANSACTION LOG\n");
    fprintf(log, "========================================\n\n");
    
    while (total_processed < expected_transactions) {
        if (read_pipe(data->read_pipe, &trans, sizeof(Transaction))) {
            total_processed++;
            
            // Process transaction
            resp = process_transaction(&trans, data->account_balances, data->num_accounts);
            
            if (strcmp(resp.status, "APPROVED") == 0) {
                data->approved_transactions++;
                data->total_amount += trans.amount;
            } else {
                data->denied_transactions++;
            }
            
            // Log to file
            fprintf(log, "[%s] Branch %d - %s %s $%.2f: %s (Balance: $%.2f)\n", 
                    trans.timestamp, trans.branch_id, trans.transaction_type,
                    trans.account_number, trans.amount, resp.status, resp.new_balance);
            
            // Display on console
            if (strcmp(resp.status, "APPROVED") == 0) {
                safe_printf("[SERVER] ✅ Branch %d - %s $%.2f %s - New balance: $%.2f\n", 
                       trans.branch_id, trans.transaction_type, trans.amount,
                       trans.account_number, resp.new_balance);
            } else {
                safe_printf("[SERVER] ❌ Branch %d - %s DENIED - %s\n", 
                       trans.branch_id, trans.account_number, resp.message);
            }
            
            // Small delay
            sleep_ms(10);
        }
    }
    
    fclose(log);
    
    double end_time = get_time_ms();
    double total_time = end_time - data->start_time;
    double throughput = (expected_transactions / total_time) * 1000; // transactions per second
    
    safe_printf("\n========================================\n");
    safe_printf("CENTRAL BANK - END OF DAY SUMMARY\n");
    safe_printf("========================================\n");
    safe_printf("Total Transactions : %d\n", total_processed);
    safe_printf("Approved           : %d\n", data->approved_transactions);
    safe_printf("Denied             : %d\n", data->denied_transactions);
    safe_printf("Total Amount       : $%.2f\n", data->total_amount);
    safe_printf("Processing Time    : %.0f ms\n", total_time);
    safe_printf("Throughput         : %.1f tx/sec\n", throughput);
    safe_printf("Log saved to       : bank_transactions.log\n");
    safe_printf("========================================\n");
    
    return NULL;
}

// ==================== MAIN FUNCTION ====================
int main() {
    printf("\n============================================================\n");
    printf("     CENTRAL BANKING SYSTEM - IPC USING PIPES (Linux)\n");
    printf("============================================================\n");
    printf("Scenario: Multiple bank branches sending transactions to\n");
    printf("          Central Bank Server using Inter Process Communication\n");
    printf("============================================================\n\n");
    
    srand(time(NULL));
    
    // Create pipe - FIXED: using renamed function
    PipeHandle pipe;
    if (!create_pipe_handle(&pipe)) {
        printf("Pipe creation failed\n");
        return 1;
    }
    
    // Initialize account balances (10 accounts)
    int num_accounts = 10;
    double *account_balances = malloc(num_accounts * sizeof(double));
    for (int i = 0; i < num_accounts; i++) {
        account_balances[i] = 1000.00 + (rand() % 9000); // $1000 - $10000
    }
    
    // Start timing
    double start_time = get_time_ms();
    
    // Create branch threads (3 branches)
    pthread_t branch_threads[3];
    BranchThreadData branch_data[3];
    int branch_ids[3] = {101, 102, 103};
    
    for (int i = 0; i < 3; i++) {
        branch_data[i].branch_id = branch_ids[i];
        branch_data[i].num_transactions = 5;  // Each branch sends 5 transactions
        branch_data[i].write_pipe = &pipe;
        branch_data[i].approved_count = 0;
        branch_data[i].total_amount = 0;
        
        pthread_create(&branch_threads[i], NULL, bank_branch_thread, &branch_data[i]);
    }
    
    // Small delay to ensure branches start before central server
    sleep_ms(100);
    
    // Create central server thread
    CentralServerData server_data;
    server_data.read_pipe = &pipe;
    server_data.num_branches = 3;
    server_data.total_transactions = 5;
    server_data.approved_transactions = 0;
    server_data.denied_transactions = 0;
    server_data.total_amount = 0;
    server_data.account_balances = account_balances;
    server_data.num_accounts = num_accounts;
    server_data.start_time = start_time;
    
    pthread_t server_thread;
    pthread_create(&server_thread, NULL, central_server_thread, &server_data);
    
    // Wait for all threads to complete
    for (int i = 0; i < 3; i++) {
        pthread_join(branch_threads[i], NULL);
    }
    pthread_join(server_thread, NULL);
    
    // Cleanup
    close_pipe(&pipe);
    pthread_mutex_destroy(&console_mutex);
    free(account_balances);
    
    printf("\n============================================================\n");
    printf("     IPC SIMULATION COMPLETE\n");
    printf("============================================================\n");
    printf("OK - Anonymous pipes: Bank Branches -> Central Server\n");
    printf("OK - All transactions processed successfully\n");
    printf("============================================================\n\n");
    
    return 0;
}
