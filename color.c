#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#define ERR_FILE_ARG_NOT_FOUND          (1)
#define ERR_CANNOT_OPEN_FOR_WRITE       (2)

#define KRED "\033[31m"
#define KGRN "\033[32m"
#define KYEL "\033[33m"
#define KBLU "\033[34m"
#define KCLR "\033[0m"

struct color_commands {
    const char *ansi_code;
    const char *style;
};

struct color_commands cc[] = {
    {
        .ansi_code = "\033[31m",
        .style = "red",
    },
    {
        .ansi_code = "\033[32m",
        .style = "green",
    },
    {
        .ansi_code = "\033[33m",
        .style = "yellow",
    },
    {
        .ansi_code = "\033[34m",
        .style = "blue",
    },
    // {
    //     .ansi_code = "\033[0m",
    //     .style = "black",
    // },
};

int main (int argc, char *argv[]) 
{
    // float num, time;
    long line_count = 0;
    FILE *fptr_in, *fptr_out;
    char file_out[FILENAME_MAX];
    char line[1000], out_line[1100];
    bool debug = false;

    if (argc < 2)
    {
        printf("%s color convert file: argv[1] to argv[1].html\r\n", argv[0]);
        exit(ERR_FILE_ARG_NOT_FOUND);
    }

    if ((fptr_in = fopen(argv[1],"r")) == NULL)
    {
        printf("Error opening file %s\r\n", argv[1]);
        exit(ERR_FILE_ARG_NOT_FOUND);
    }

    sprintf(file_out, "%s.html", argv[1]);

    fptr_out = fopen(file_out, "w");

    if (fptr_out == NULL) {
        printf("Error!  couldn't open %s for output\r\n", file_out);
        exit(ERR_CANNOT_OPEN_FOR_WRITE);
    }


    fputs("<!doctype html> <html> <head> <style>  p {  margin-top: 0em ; margin-bottom: 0em ; style=\"font-family:courier;\"  }  </style> </head> <body>", fptr_out);

    // light gray background makes colors like yellow readable
    fputs("<body style=\"background-color:lightgray;\"> </body>", fptr_out);

    do
    {
        bool found = false;
        // line_items = fscanf (fptr_in, "%f,%f", &time, &num);
        if (fgets(line, sizeof(line)-1, fptr_in ) != NULL)
        {
            line_count++;
            found = false;
            for (int i = 0; i < sizeof(cc) / sizeof(cc[0]); i ++) 
            {
                char *kclr = strstr(line, "\033[0m");
                if (kclr != NULL)
                {
                    *kclr++ = '<';
                    *kclr++ = 'b';
                    *kclr++ = 'r';
                    *kclr++ = '>';
                    // *kclr = 0;
                }

                char *code = strstr(line, cc[i].ansi_code );
                if (code != NULL)
                {
                    sprintf(out_line, "<p style=\"color:%s;\">%s</p>", cc[i].style, code + strlen(cc[i].ansi_code));
                    fputs(out_line, fptr_out);
                    found = true;
                    break;
                }
            }

            if (!found) {

                char *kclr = strstr(line, "\r\n");
                if (kclr != NULL)
                {
                    *kclr = 0;
                    sprintf(out_line, "%s%s", line, "<br>" );
                    fputs(out_line, fptr_out);
                }
                else 
                {
                    fputs(line, fptr_out);
                }
            }
        }

        if (feof(fptr_in)) {
            if (debug) printf("EOF after %ld lines\r\n", line_count);
            break;
        }
    } while (1);

    fputs("<\body>", fptr_out);

    fclose(fptr_in);
    fclose(fptr_out);

    if (debug) printf("done\r\n");

    return 0;
}
