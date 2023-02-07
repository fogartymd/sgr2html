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
    float num, time;
    long line_count = 0;
    FILE *fptr_in, *fptr_out;
    char file_out[FILENAME_MAX];
    char line[1000], out_line[1100];

    if ((fptr_in = fopen(argv[1],"r")) == NULL)
    {
        printf("Error! opening file %s", argv[1]);
        exit(ERR_FILE_ARG_NOT_FOUND);
    }

    sprintf(file_out, "%s.html", argv[1]);

    fptr_out = fopen(file_out, "w");

    if (fptr_out == NULL) {
        printf("Error!  couldn't open %s for output\r\n", file_out);
        exit(ERR_CANNOT_OPEN_FOR_WRITE);
    }

    printf("%s color convert file: %s to %s\r\n", argv[0], argv[1], file_out);

    fputs("<!doctype html> <html> <head> <style>  p {  margin-top: 0em ; margin-bottom: 0em ; style=\"font-family:courier;\"  }  </style> </head> <body>", fptr_out);
// "
// <!doctype html>
// <html>
// <head>
//   <style>
//     p {
//       margin-top: 0em ;
//       margin-bottom: 0em ;
//       style="font-family:courier;"
//     }
//   </style>
// </head>
// <body>


    do
    {
        bool found = false;
        // line_items = fscanf (fptr_in, "%f,%f", &time, &num);
        if (fgets(line, sizeof(line)-1, fptr_in ) != NULL)
        {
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
            puts("got feof");
            break;
        }
    } while (1);

    fputs("<\body>", fptr_out);

    fclose(fptr_in);
    fclose(fptr_out);
    printf("Done\r\n");
#if 0
    samples = malloc(line_count * sizeof(float));

    rewind(fptr_in);
    for (long i = 0; i < line_count; i++) 
    {
        fscanf (fptr_in, "%f", &samples[i]);
    }
    fclose(fptr_in); 


    long off_peak = find_negative_peak(samples, line_count, - 2.0);
    if (off_peak < 0) {
        printf("terminal peak not detected\r\n");
        exit(ERR_NO_TERMINAL_PEAK);
    }
    // printf("off_peak@ %ld", off_peak);

    int run_time = (int) (SAMPLE_PERIOD_MS * (off_peak - inrush_peak));
    // printf("peaks detected for total run time of %ld samples (%d ms)\r\n", off_peak - inrush_peak, run_time);

    if (run_time < RUN_TIME_LOW) {
        printf("run time too short < %d\r\n", RUN_TIME_LOW);
        exit(ERR_RUN_TIME_TOO_SHORT);
    }
    
    if (run_time > RUN_TIME_HIGH) {
        printf("run time too long > %d\r\n", RUN_TIME_HIGH);
        exit(ERR_RUN_TIME_TOO_LONG);
    }

    double average = 0;
    for (int i = inrush_peak; i < off_peak; i++) 
    {
        average += samples[i];
    }
    average /= off_peak - inrush_peak;
    average *= 1000; // convert from A to mA

    // printf("average current = %1.3f mA\r\n", average);
    if (average < MEAN_CURRENT_LOW) {
        printf("average current too low < %d\r\n", MEAN_CURRENT_LOW);
        exit(ERR_AVERAGE_CURRENT_TOO_LOW);
    }

    if (average > MEAN_CURRENT_HIGH) {
        printf("average current too high > %d\r\n", MEAN_CURRENT_HIGH);
        exit(ERR_AVERAGE_CURRENT_TOO_HIGH);
    }

    free(samples);
    
    printf("######     #     #####   ##### \r\n");
    printf("#     #   # #   #     # #     #\r\n");
    printf("#     #  #   #  #       #      \r\n");
    printf("######  #     #  #####   #####\r\n");
    printf("#       #######       #       #\r\n");
    printf("#       #     # #     # #     #\r\n");
    printf("#       #     #  #####   #####\r\n");
#endif

    return 0;
}
