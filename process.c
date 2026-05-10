#include "headers.h"

int remainingtime;

int main(int agrc, char * argv[])
{
    initClk();
    
    if (agrc < 2) {
        exit(1);
    }
    
    remainingtime = atoi(argv[1]);
    
    int last_clk = getClk();
    while (remainingtime > 0)
    {
        int current_clk = getClk();
        if (current_clk > last_clk) {
            remainingtime--;
            last_clk = current_clk;
        }
    }
    
    destroyClk(false);
    return 0;
}
