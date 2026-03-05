#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <windows.h>  // For Sleep() and performance counters

// ==================== BANKING SHARED RESOURCES ====================
double account_balance = 10000.00;
int transaction_counter = 0;

// Synchronization primitive
pthread_mutex_t balance_mutex;

// Windows-compatible sleep function (milliseconds)
void sleep_ms(int ms) {
    Sleep(ms);
}

// Windows-compatible high-resolution timing
double get_time_ms() {
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (double)count.QuadPart * 1000.0 / (double)freq.QuadPart;
}

// --- Thread Data Structure ---
typedef struct {
    int employee_id;
    int transfers;
    double amount;
    int use_sync;
} thread_data_t;

// ==================== BANKING THREAD FUNCTION ====================
void* employee_thread(void* arg) {
    thread_data_t* data = (thread_data_t*)arg;
    
    for (int i = 0; i < data->transfers; i++) {
        if (data->use_sync) {
            // SAFE: With mutex lock
            pthread_mutex_lock(&balance_mutex);
            account_balance += data->amount;
            transaction_counter++;
            pthread_mutex_unlock(&balance_mutex);
        } else {
            // UNSAFE: Race condition!
            double old_balance = account_balance;  // READ
            sleep_ms(1);  // 1ms delay to make race obvious
            account_balance = old_balance + data->amount;  // WRITE (based on stale read)
            
            int temp = transaction_counter;
            sleep_ms(1);
            transaction_counter = temp + 1;
        }
    }
    
    printf("Employee %d: Completed %d transfers. Total transactions: %d\n", 
           data->employee_id, data->transfers, transaction_counter);
    
    return NULL;
}

// ==================== MAIN FUNCTION ====================
int main(int argc, char* argv[]) {
    if (argc != 4) {
        printf("\nUSAGE: %s <num_employees> <transfers_each> <use_sync>\n", argv[0]);
        printf("  num_employees  : Number of employees transferring money\n");
        printf("  transfers_each : How many transfers each employee does\n");
        printf("  use_sync       : 0 = RACE CONDITION, 1 = SYNCHRONIZED\n");
        printf("\nEXAMPLES:\n");
        printf("  %s 5 10 0   # Show RACE CONDITION (problem)\n", argv[0]);
        printf("  %s 5 10 1   # Show SYNCHRONIZED (solution)\n", argv[0]);
        return 1;
    }
    
    int num_employees = atoi(argv[1]);
    int transfers_each = atoi(argv[2]);
    int use_sync = atoi(argv[3]);
    int total_expected = num_employees * transfers_each;
    double expected_balance = account_balance + (total_expected * 100.0);
    
    printf("\n============================================================\n");
    printf("     BANKING SYSTEM SYNCHRONIZATION SIMULATOR\n");
    printf("============================================================\n");
    printf("Scenario: %s\n", 
           use_sync ? "WITH Synchronization (SAFE)" : "WITHOUT Synchronization (RACE CONDITION)");
    printf("============================================================\n");
    printf("Initial Balance:        $%.2f\n", account_balance);
    printf("Employees:              %d\n", num_employees);
    printf("Transfers per Employee: %d\n", transfers_each);
    printf("Amount per Transfer:    $100.00\n");
    printf("Total Expected Transfers: %d\n", total_expected);
    printf("Expected Final Balance: $%.2f\n", expected_balance);
    printf("============================================================\n\n");
    
    // Initialize mutex if needed
    if (use_sync) {
        pthread_mutex_init(&balance_mutex, NULL);
    }
    
    // Performance timing
    double start_time = get_time_ms();
    
    // Create employee threads
    pthread_t threads[num_employees];
    thread_data_t data[num_employees];
    
    for (int i = 0; i < num_employees; i++) {
        data[i].employee_id = i + 1;
        data[i].transfers = transfers_each;
        data[i].amount = 100.00;
        data[i].use_sync = use_sync;
        pthread_create(&threads[i], NULL, employee_thread, &data[i]);
    }
    
    // Wait for all employees to finish
    for (int i = 0; i < num_employees; i++) {
        pthread_join(threads[i], NULL);
    }
    
    double end_time = get_time_ms();
    double duration_ms = end_time - start_time;
    
    int total_ops = num_employees * transfers_each;
    double avg_latency_us = (duration_ms * 1000.0) / total_ops;
    double throughput_ops_per_sec = total_ops / (duration_ms / 1000.0);
    
    printf("\n============================================================\n");
    printf("                     FINAL RESULTS\n");
    printf("============================================================\n");
    printf("Final Account Balance:     $%.2f\n", account_balance);
    printf("Expected Balance:          $%.2f\n", expected_balance);
    printf("Transaction Counter:       %d / %d\n", transaction_counter, total_expected);
    
    if (account_balance == expected_balance && transaction_counter == total_expected) {
        printf("\n✅ SUCCESS: Data integrity maintained!\n");
    } else {
        int lost_transfers = total_expected - transaction_counter;
        double lost_money = expected_balance - account_balance;
        
        printf("\n❌ RACE CONDITION DETECTED!\n");
        printf("   Lost: $%.2f (%d transfers were overwritten!)\n", lost_money, lost_transfers);
    }
    
    printf("\n=== PERFORMANCE METRICS ===\n");
    printf("Total Duration:          %.2f ms\n", duration_ms);
    printf("Average Op Latency:      %.3f us/op\n", avg_latency_us);
    printf("Throughput:              %.2f ops/second\n", throughput_ops_per_sec);
    printf("============================================================\n");
    
    // Cleanup
    if (use_sync) {
        pthread_mutex_destroy(&balance_mutex);
    }
    
    return 0;
}