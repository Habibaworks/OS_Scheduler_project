#include "headers.h"

void clearResources(int);
int msgq_id;

int main(int argc, char * argv[])
{
    signal(SIGINT, clearResources);
    
    int chosen_algo, quantum = 0;
    
    FILE *pFile = fopen("processes.txt", "r");
    if(pFile == NULL) {
        printf("Error opening processes.txt\n");
        exit(1);
    }

    struct processData *processes = malloc(100 * sizeof(struct processData)); 
    int p_count = 0;

    char line[100];
    while(fgets(line, sizeof(line), pFile)) {
        if(line[0] == '#') continue;
        sscanf(line, "%d\t%d\t%d\t%d", &processes[p_count].id, &processes[p_count].arrivaltime, &processes[p_count].runningtime, &processes[p_count].priority);
        p_count++;
    }
    fclose(pFile);

    printf("Choose Scheduling Algorithm:\n1. HPF\n2. SJN\n3. RR\n> ");
    scanf("%d", &chosen_algo);
    if(chosen_algo == 3) {
        printf("Enter Quantum: ");
        scanf("%d", &quantum);
    }

    
    
    msgq_id = msgget(MSGKEY, IPC_CREAT | 0666);
    if (msgq_id == -1) {
        perror("Error creating message queue");
        exit(1);
    }

    
    int pid_clk = fork();
    if(pid_clk == 0) {
        execl("./clk.out", "clk.out", NULL);
    }

    int pid_scheduler = fork();
    if(pid_scheduler == 0) {
        char algo_str[10], quantum_str[10];
        sprintf(algo_str, "%d", chosen_algo);
        sprintf(quantum_str, "%d", quantum);
        execl("./scheduler.out", "scheduler.out", algo_str, quantum_str, NULL);
    }

    initClk();

    int current_p = 0;
    struct msgbuff message;

    while(1) {
        int current_time = getClk();
        
        while(current_p < p_count && processes[current_p].arrivaltime <= current_time) {
            message.mtype = 1;
            message.pData = processes[current_p];
            if (msgsnd(msgq_id, &message, sizeof(message.pData), 0) == -1) {
                perror("Error sending process");
            } else {
                printf("Generator: Sent Process %d at time %d\n", processes[current_p].id, current_time);
            }
            current_p++;
        }
        
        if (current_p == p_count) break;
        sleep(1);
    }
    
    // Send Final Signal
    message.mtype = 1;
    message.pData.id = -1;
    msgsnd(msgq_id, &message, sizeof(message.pData), 0);
    printf("Generator: Sent Final Signal (-1)\n"); 

    waitpid(pid_scheduler, NULL, 0);
    
    destroyClk(true);
}

void clearResources(int signum)
{
    msgctl(msgq_id, IPC_RMID, NULL);
    exit(0);
}
