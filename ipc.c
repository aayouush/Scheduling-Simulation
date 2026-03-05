#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <process.h>
#include <time.h>

// ==================== BANKING IPC USING PIPES (Windows) ====================

// Global mutex for console output
HANDLE console_mutex;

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
    WaitForSingleObject(console_mutex, INFINITE);
    
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    
    ReleaseMutex(console_mutex);
}

// Windows-compatible sleep function (milliseconds)
void sleep_ms(int ms) {
    Sleep(ms);
}

// Get current timestamp (Windows compatible)
void get_timestamp(char *buffer, size_t size) {
    time_t rawtime;
    struct tm *timeinfo;
    time(&rawtime);
    timeinfo = localtime(&rawtime);
    strftime(buffer, size, "%H:%M:%S", timeinfo);
}

// Windows high-resolution timing
double get_time_ms() {
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (double)count.QuadPart * 1000.0 / (double)freq.QuadPart;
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
    
    // Update balance (in real system this would be atomic)
    account_balances[account_idx] = new_balance;
    resp.new_balance = new_balance;
    
    return resp;
}

// ==================== PIPE STRUCTURE (Windows) ====================
typedef struct {
    HANDLE read_handle;
    HANDLE write_handle;
} PipeHandle;

// Create a pipe (Windows)
int create_pipe(PipeHandle *pipe) {
    SECURITY_ATTRIBUTES sa = {sizeof(SECURITY_ATTRIBUTES), NULL, TRUE};
    return CreatePipe(&pipe->read_handle, &pipe->write_handle, &sa, 0);
}

// Write to pipe (Windows)
int write_pipe(PipeHandle *pipe, void *data, int size) {
    DWORD bytes_written;
    return WriteFile(pipe->write_handle, data, size, &bytes_written, NULL);
}

// Read from pipe (Windows)
int read_pipe(PipeHandle *pipe, void *buffer, int size) {
    DWORD bytes_read;
    return ReadFile(pipe->read_handle, buffer, size, &bytes_read, NULL);
}

// Close pipe handles
void close_pipe(PipeHandle *pipe) {
    CloseHandle(pipe->read_handle);
    CloseHandle(pipe->write_handle);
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
    double total_amount;  // ← THIS WAS MISSING!
    double *account_balances;
    int num_accounts;
    double start_time;
} CentralServerData;

// ==================== BANK BRANCH THREAD ====================
unsigned int __stdcall bank_branch_thread(void *arg) {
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
    
    return 0;
}

// ==================== CENTRAL BANK SERVER THREAD ====================
unsigned int __stdcall central_server_thread(void *arg) {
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
    
    return 0;
}

// ==================== MAIN FUNCTION ====================
int main() {
    // Create console mutex
    console_mutex = CreateMutex(NULL, FALSE, NULL);
    
    printf("\n============================================================\n");
    printf("     CENTRAL BANKING SYSTEM - IPC USING PIPES (Windows)\n");
    printf("============================================================\n");
    printf("Scenario: Multiple bank branches sending transactions to\n");
    printf("          Central Bank Server using Inter Process Communication\n");
    printf("============================================================\n\n");
    
    // Fix console output for Windows
    SetConsoleOutputCP(CP_UTF8);
    
    srand(time(NULL));
    
    // Create pipe
    PipeHandle pipe;
    if (!create_pipe(&pipe)) {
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
    HANDLE branch_threads[3];
    BranchThreadData branch_data[3];
    int branch_ids[3] = {101, 102, 103};
    
    for (int i = 0; i < 3; i++) {
        branch_data[i].branch_id = branch_ids[i];
        branch_data[i].num_transactions = 5;  // Each branch sends 5 transactions
        branch_data[i].write_pipe = &pipe;
        branch_data[i].approved_count = 0;
        branch_data[i].total_amount = 0;
        
        branch_threads[i] = (HANDLE)_beginthreadex(
            NULL, 0, bank_branch_thread, &branch_data[i], 0, NULL
        );
    }
    
    // Small delay to ensure branches start before central server
    sleep_ms(100);
    
    // Create central server thread
    CentralServerData server_data;
    server_data.read_pipe = &pipe;
    server_data.num_branches = 3;
    server_data.total_transactions = 5;  // matches num_transactions per branch
    server_data.approved_transactions = 0;
    server_data.denied_transactions = 0;
    server_data.total_amount = 0;  // ← NOW IT'S HERE!
    server_data.account_balances = account_balances;
    server_data.num_accounts = num_accounts;
    server_data.start_time = start_time;
    
    HANDLE server_thread = (HANDLE)_beginthreadex(
        NULL, 0, central_server_thread, &server_data, 0, NULL
    );
    
    // Wait for all threads to complete
    WaitForMultipleObjects(3, branch_threads, TRUE, INFINITE);
    WaitForSingleObject(server_thread, INFINITE);
    
    // Close handles
    for (int i = 0; i < 3; i++) {
        CloseHandle(branch_threads[i]);
    }
    CloseHandle(server_thread);
    close_pipe(&pipe);
    CloseHandle(console_mutex);
    free(account_balances);
    
    printf("\n============================================================\n");
    printf("     IPC SIMULATION COMPLETE\n");
    printf("============================================================\n");
    printf("OK - Anonymous pipes: Bank Branches -> Central Server\n");
    printf("OK - All transactions processed successfully\n");
    printf("============================================================\n\n");
    
    return 0;
}