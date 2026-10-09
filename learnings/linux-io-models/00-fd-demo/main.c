#include <stdio.h>

int main(void)
{
    char line[256];

    // sdtin/stdout/stderr
    fgets(line, sizeof line, stdin);
    printf("out: %s", line);
    fprintf(stderr, "err: %s", line);

    // adding fd:
    FILE *log = fopen("log.txt", "w");
    fprintf(log, "log: %s", line);
    fclose(log);

    return 0;
}