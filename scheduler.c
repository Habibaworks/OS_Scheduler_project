#include "headers.h"
#include <math.h>

struct Node {
    struct processData pData;
    int pid;
    int remaining_time;
    int wait_time;
    int start_time;     // Time when current execution started (for quantum calc)
    struct Node* next;
};

struct Node* head = NULL;
struct Node* running_process = NULL;

// Variables for Statistics
float total_wta = 0;
float total_waiting = 0;
float total_run_time = 0;
float wta_values[1000]; 
int finished_count = 0;
FILE *logFile;

// Global Quantum variable
int quantum_start_time = 0;

void insert(struct processData p, int algo) {
    struct Node* newNode = (struct Node*)malloc(sizeof(struct Node));
    newNode->pData = p;
    newNode->pid = 0;
    newNode->remaining_time = p.runningtime;
    newNode->wait_time = 0;
    newNode->start_time = -1;
    newNode->next = NULL;

    if (head == NULL) {
        head = newNode;
        return;
    }

    // SJN (Sort by Running Time)
    if (algo == 2) { 
        
	if (running_process == NULL && p.runningtime < head->pData.runningtime) {
            newNode->next = head;
            head = newNode;
        } else {
            struct Node* temp = head;
            while (temp->next != NULL && temp->next->pData.runningtime <= p.runningtime) {
                temp = temp->next;
            }
            newNode->next = temp->next;
            temp->next = newNode;
        }
    }
    // HPF (Sort by Priority)
    else if (algo == 1) { 
        if (p.priority < head->pData.priority) {
            newNode->next = head;
            head = newNode;
        } else {
            struct Node* temp = head;
            while (temp->next != NULL && temp->next->pData.priority <= p.priority) {
                temp = temp->next;
            }
            newNode->next = temp->next;
            temp->next = newNode;
        }
    }
    // RR (FCFS for Queue - Add to Tail)
    else { 
        struct Node* temp = head;
        while (temp->next != NULL) {
            temp = temp->next;
        }
        temp->next = newNode;
    }
}

// Remove Head
void pop() {
    if (head != NULL) {
        struct Node* temp = head;
        head = head->next;
        free(temp);
    }
}

// Move Head to Tail (For RR)
void rotate_queue() {
    if (head == NULL || head->next == NULL) return; // No rotation needed if 0 or 1 node
    
    struct Node* current = head;
    struct Node* newHead = head->next;
    
    // Find tail
    struct Node* temp = head;
    while(temp->next != NULL) {
        temp = temp->next;
    }
    
    temp->next = current;
    current->next = NULL;
    head = newHead;
}

int calculate_current_wait(struct Node* p, int current_time) {
    return (current_time - p->pData.arrivaltime) - (p->pData.runningtime - p->remaining_time);
}

int main(int argc, char * argv[])
{
    initClk();
    
    int msgq_id = msgget(MSGKEY, 0666);
    struct msgbuff message;

    if (argc < 3) {
        printf("Usage: ./scheduler.out <algo> <quantum>\n");
        destroyClk(true);
        exit(1);
    }

    int chosen_algo = atoi(argv[1]);
    int quantum = atoi(argv[2]);
    bool generation_finished = false; 

    logFile = fopen("scheduler.log", "w");
    fprintf(logFile, "#At time x process y state arr w total z remain y wait k\n");

    printf("Scheduler Started. Algo: %d, Quantum: %d\n", chosen_algo, quantum);

    while(1) {
        // 1. Receive new processes
        while (msgrcv(msgq_id, &message, sizeof(message.pData), 0, IPC_NOWAIT) != -1) {
            if(message.pData.id == -1) {
                generation_finished = true;
                break;
            }
            insert(message.pData, chosen_algo);
        }

        // 2. Check running process status (Finished?)
        if (running_process != NULL) {
            int stat;
            int finished = waitpid(running_process->pid, &stat, WNOHANG);
            
            if (finished > 0) {
                int current_time = getClk();
                running_process->remaining_time = 0;
                
                int TA = current_time - running_process->pData.arrivaltime;
                double WTA = (double)TA / running_process->pData.runningtime;
                int wait = TA - running_process->pData.runningtime;

                fprintf(logFile, "At time %d process %d finished arr %d total %d remain 0 wait %d TA %d WTA %.2f\n",
                        current_time, running_process->pData.id, running_process->pData.arrivaltime,
                        running_process->pData.runningtime, wait, TA, WTA);
                
                printf("Finished Process %d at %d\n", running_process->pData.id, current_time);

                total_wta += WTA;
                total_waiting += wait;
                total_run_time += running_process->pData.runningtime;
                wta_values[finished_count] = WTA;
                finished_count++;

                running_process = NULL;
                pop(); // Remove finished process from head
            }
        }

        // 3. Execution Logic
        
        // ============ ALGO 1: HPF (Preemptive) ============
        if (chosen_algo == 1) {
            if (head != NULL) {
                if (running_process == NULL) {
                    running_process = head;
                    int current_time = getClk();
                    int wait = calculate_current_wait(running_process, current_time);

                    if (running_process->pid == 0) { // Start
                        int pid = fork();
                        if (pid == 0) {
                            char rt_str[10];
                            sprintf(rt_str, "%d", running_process->pData.runningtime);
                            execl("./process.out", "process.out", rt_str, NULL);
                        }
                        running_process->pid = pid;
                        running_process->start_time = current_time;
                        fprintf(logFile, "At time %d process %d started arr %d total %d remain %d wait %d\n",
                            current_time, running_process->pData.id, running_process->pData.arrivaltime,
                            running_process->pData.runningtime, running_process->pData.runningtime, wait);
                    } else { // Resume
                        kill(running_process->pid, SIGCONT);
                        fprintf(logFile, "At time %d process %d resumed arr %d total %d remain %d wait %d\n",
                            current_time, running_process->pData.id, running_process->pData.arrivaltime,
                            running_process->pData.runningtime, running_process->remaining_time, wait);
                    }
                }
                else if (head->pData.priority < running_process->pData.priority) {
                    // Preemption
                    int current_time = getClk();
                    kill(running_process->pid, SIGSTOP);
                    
                    int ran_for = current_time - running_process->start_time;
                    running_process->remaining_time -= ran_for; 
                    int wait = calculate_current_wait(running_process, current_time);

                    fprintf(logFile, "At time %d process %d stopped arr %d total %d remain %d wait %d\n",
                            current_time, running_process->pData.id, running_process->pData.arrivaltime,
                            running_process->pData.runningtime, running_process->remaining_time, wait);

                    running_process = head;
                    wait = calculate_current_wait(running_process, current_time);

                    if (running_process->pid == 0) { // Start New
                        int pid = fork();
                        if (pid == 0) {
                            char rt_str[10];
                            sprintf(rt_str, "%d", running_process->pData.runningtime);
                            execl("./process.out", "process.out", rt_str, NULL);
                        }
                        running_process->pid = pid;
                        running_process->start_time = current_time;
                        fprintf(logFile, "At time %d process %d started arr %d total %d remain %d wait %d\n",
                            current_time, running_process->pData.id, running_process->pData.arrivaltime,
                            running_process->pData.runningtime, running_process->pData.runningtime, wait);
                    } else { // Resume New
                        kill(running_process->pid, SIGCONT);
                        running_process->start_time = current_time;
                        fprintf(logFile, "At time %d process %d resumed arr %d total %d remain %d wait %d\n",
                            current_time, running_process->pData.id, running_process->pData.arrivaltime,
                            running_process->pData.runningtime, running_process->remaining_time, wait);
                    }
                }
            }
        }
        // ============ ALGO 2: SJN (Non-Preemptive) ============
        else if (chosen_algo == 2) {
            if (running_process == NULL && head != NULL) {
                running_process = head;
                int current_time = getClk();
                int wait = calculate_current_wait(running_process, current_time);

                int pid = fork();
                if (pid == 0) {
                    char rt_str[10];
                    sprintf(rt_str, "%d", running_process->pData.runningtime);
                    execl("./process.out", "process.out", rt_str, NULL);
                }
                running_process->pid = pid;
                running_process->start_time = current_time;
                
                fprintf(logFile, "At time %d process %d started arr %d total %d remain %d wait %d\n",
                        current_time, running_process->pData.id, running_process->pData.arrivaltime,
                        running_process->pData.runningtime, running_process->pData.runningtime, wait);
            }
        }
        // ============ ALGO 3: RR (Round Robin) ============
        else if (chosen_algo == 3) {
            // Case A: Nothing running, pick Head
            if (running_process == NULL && head != NULL) {
                running_process = head;
                int current_time = getClk();
                quantum_start_time = current_time;
                int wait = calculate_current_wait(running_process, current_time);

                if (running_process->pid == 0) { // Start
                    int pid = fork();
                    if (pid == 0) {
                        char rt_str[10];
                        sprintf(rt_str, "%d", running_process->pData.runningtime);
                        execl("./process.out", "process.out", rt_str, NULL);
                    }
                    running_process->pid = pid;
                    running_process->start_time = current_time;
                    fprintf(logFile, "At time %d process %d started arr %d total %d remain %d wait %d\n",
                        current_time, running_process->pData.id, running_process->pData.arrivaltime,
                        running_process->pData.runningtime, running_process->pData.runningtime, wait);
                } else { // Resume
                    kill(running_process->pid, SIGCONT);
                    running_process->start_time = current_time;
                    fprintf(logFile, "At time %d process %d resumed arr %d total %d remain %d wait %d\n",
                        current_time, running_process->pData.id, running_process->pData.arrivaltime,
                        running_process->pData.runningtime, running_process->remaining_time, wait);
                }
            }
            // Case B: Process Running, Check Quantum
            else if (running_process != NULL) {
                int current_time = getClk();
                // Check if Quantum expired
                if ((current_time - quantum_start_time) >= quantum) {
                    
                    kill(running_process->pid, SIGSTOP); // Stop
                    
                    // Update stats
                    int ran_for = current_time - running_process->start_time;
                    running_process->remaining_time -= ran_for;
                    int wait = calculate_current_wait(running_process, current_time);

                    fprintf(logFile, "At time %d process %d stopped arr %d total %d remain %d wait %d\n",
                            current_time, running_process->pData.id, running_process->pData.arrivaltime,
                            running_process->pData.runningtime, running_process->remaining_time, wait);

                    // Move Head to Tail
                    rotate_queue();
                    running_process = NULL; // Force scheduler to pick next head
                }
            }
        }

        // Exit Condition
        if (generation_finished && head == NULL && running_process == NULL) {
            printf("Scheduler: All work done. Generating Perf file...\n");
            
            FILE *perfFile = fopen("scheduler.perf", "w");
            int total_time = getClk(); 
            double cpu_utilization = (total_run_time / total_time) * 100;
            double avg_wta = total_wta / finished_count;
            double avg_waiting = total_waiting / finished_count;
            
            double sum_sq_diff = 0;
            for(int i=0; i<finished_count; i++) {
                sum_sq_diff += pow((wta_values[i] - avg_wta), 2);
            }
            double std_dev = sqrt(sum_sq_diff / finished_count);

            fprintf(perfFile, "CPU utilization = %.2f%%\n", cpu_utilization);
            fprintf(perfFile, "Avg WTA = %.2f\n", avg_wta);
            fprintf(perfFile, "Avg Waiting = %.2f\n", avg_waiting);
            fprintf(perfFile, "Std WTA = %.2f\n", std_dev);
            
            fclose(perfFile);
            fclose(logFile);
            break;
        }

        sleep(1); 
    }
    
    destroyClk(true);
    return 0;
}
