#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <getopt.h>
#include "common.h"

/* Functions implemented in gen.c */

int read_word(const char **definition, char *output, size_t output_size);

level_t find_severity(const char *severity);

int parse_def(
    const char *definition,
    char *event_ID,
    size_t ID_size,
    level_t *event_severity,
    char *event_msg,
    size_t msg_size
);

int parse_h_command(
    int argc,
    char *argv[],
    int *num_producers,
    int *repetitions,
    char **reps_string
);


/* Test counters */

int passed = 0;
int total = 0;

void report_test(const char *name, int success)
{
    total++;

    if (success) {
        printf("PASS: %s\n", name);
        passed++;
    } else {
        printf("FAIL: %s\n", name);
    }
}


/* =========================================
   TEST 1: read_word()
   ========================================= */

void test_read_word(void)
{
    char word[32];

    /* Normal word */
    const char *input1 = "EVENT INFO";
    const char *p1 = input1;

    report_test(
        "read_word reads a normal word",
        read_word(&p1, word, sizeof(word)) == 0 &&
        strcmp(word, "EVENT") == 0
    );

    /* Leading whitespace */
    const char *input2 = "   EVENT INFO";
    const char *p2 = input2;

    report_test(
        "read_word skips leading whitespace",
        read_word(&p2, word, sizeof(word)) == 0 &&
        strcmp(word, "EVENT") == 0
    );

    /* Multiple spaces */
    const char *input3 = "EVENT     INFO";
    const char *p3 = input3;

    read_word(&p3, word, sizeof(word));

    report_test(
        "read_word handles multiple spaces",
        read_word(&p3, word, sizeof(word)) == 0 &&
        strcmp(word, "INFO") == 0
    );

    /* Tab whitespace */
    const char *input4 = "\tEVENT INFO";
    const char *p4 = input4;

    report_test(
        "read_word handles tab whitespace",
        read_word(&p4, word, sizeof(word)) == 0 &&
        strcmp(word, "EVENT") == 0
    );

    /* Newline whitespace */
    const char *input5 = "\nEVENT INFO";
    const char *p5 = input5;

    report_test(
        "read_word handles newline whitespace",
        read_word(&p5, word, sizeof(word)) == 0 &&
        strcmp(word, "EVENT") == 0
    );

    /* Empty input */
    const char *input6 = "";
    const char *p6 = input6;

    report_test(
        "read_word rejects empty input",
        read_word(&p6, word, sizeof(word)) != 0
    );

    /* Whitespace-only input */
    const char *input7 = "    ";
    const char *p7 = input7;

    report_test(
        "read_word rejects whitespace-only input",
        read_word(&p7, word, sizeof(word)) != 0
    );

    /* Buffer exactly fits */
    const char *input8 = "ABC";
    const char *p8 = input8;
    char exact_buffer[4];

    report_test(
        "read_word accepts word that exactly fits buffer",
        read_word(&p8, exact_buffer, sizeof(exact_buffer)) == 0 &&
        strcmp(exact_buffer, "ABC") == 0
    );

    /* Buffer too small */
    const char *input9 = "ABCD";
    const char *p9 = input9;
    char small_buffer[4];

    report_test(
        "read_word rejects words that are too long",
        read_word(&p9, small_buffer, sizeof(small_buffer)) != 0
    );

    /* Consecutive words */
    const char *input10 = "EVENT INFO WARN";
    const char *p10 = input10;

    int success =
        read_word(&p10, word, sizeof(word)) == 0 &&
        strcmp(word, "EVENT") == 0;

    success = success &&
        read_word(&p10, word, sizeof(word)) == 0 &&
        strcmp(word, "INFO") == 0;

    success = success &&
        read_word(&p10, word, sizeof(word)) == 0 &&
        strcmp(word, "WARN") == 0;

    report_test(
        "read_word reads consecutive words in order",
        success
    );
}


/* =========================================
   TEST 2: find_severity()
   ========================================= */

void test_find_severity(void)
{
    report_test(
        "find_severity recognizes DEBUG",
        find_severity("DEBUG") == LVL_DEBUG
    );

    report_test(
        "find_severity recognizes INFO",
        find_severity("INFO") == LVL_INFO
    );

    report_test(
        "find_severity recognizes WARN",
        find_severity("WARN") == LVL_WARN
    );

    report_test(
        "find_severity recognizes ERROR",
        find_severity("ERROR") == LVL_ERROR
    );

    report_test(
        "find_severity rejects TRACE",
        find_severity("TRACE") == LVL_INVALID
    );

    report_test(
        "find_severity rejects lowercase severity",
        find_severity("info") == LVL_INVALID
    );

    report_test(
        "find_severity rejects empty string",
        find_severity("") == LVL_INVALID
    );

    report_test(
        "find_severity rejects mixed case",
        find_severity("Info") == LVL_INVALID
    );

    report_test(
        "find_severity rejects leading whitespace",
        find_severity(" INFO") == LVL_INVALID
    );

    report_test(
        "find_severity rejects similar invalid name",
        find_severity("DEBUGGING") == LVL_INVALID
    );
}


/* =========================================
   TEST 3: parse_def()
   ========================================= */

void test_parse_def(void)
{
    char event_ID[64];
    char event_msg[128];
    level_t severity;

    /* Valid definition */
    report_test(
        "parse_def parses a valid definition",
        parse_def(
            "FILE_OPEN INFO \"File opened\"",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) == 0 &&
        strcmp(event_ID, "FILE_OPEN") == 0 &&
        severity == LVL_INFO &&
        strcmp(event_msg, "File opened") == 0
    );

    /* Different valid severity */
    report_test(
        "parse_def accepts ERROR severity",
        parse_def(
            "SYSTEM_ERROR ERROR \"System failure\"",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) == 0 &&
        severity == LVL_ERROR
    );

    /* Extra whitespace */
    report_test(
        "parse_def handles extra whitespace",
        parse_def(
            "   FILE_OPEN    INFO    \"File opened\"   ",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) == 0
    );

    /* Tab-separated fields */
    report_test(
        "parse_def handles tab-separated fields",
        parse_def(
            "FILE_OPEN\tINFO\t\"File opened\"",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) == 0 &&
        strcmp(event_ID, "FILE_OPEN") == 0
    );

    /* Newline at end */
    report_test(
        "parse_def accepts newline at end",
        parse_def(
            "FILE_OPEN INFO \"File opened\"\n",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) == 0
    );

    /* CRLF at end */
    report_test(
        "parse_def accepts CRLF at end",
        parse_def(
            "FILE_OPEN INFO \"File opened\"\r\n",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) == 0
    );

    /* Missing event ID */
    report_test(
        "parse_def rejects missing event ID",
        parse_def(
            "INFO \"File opened\"",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );

    /* Missing severity */
    report_test(
        "parse_def rejects missing severity",
        parse_def(
            "FILE_OPEN \"File opened\"",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );

    /* Invalid severity */
    report_test(
        "parse_def rejects invalid severity",
        parse_def(
            "FILE_OPEN TRACE \"File opened\"",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );

    /* Missing opening quotation mark */
    report_test(
        "parse_def rejects missing opening quote",
        parse_def(
            "FILE_OPEN INFO File opened\"",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );

    /* Missing closing quotation mark */
    report_test(
        "parse_def rejects missing closing quote",
        parse_def(
            "FILE_OPEN INFO \"File opened",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );

    /* Empty message */
    report_test(
        "parse_def rejects empty message",
        parse_def(
            "FILE_OPEN INFO \"\"",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );

    /* Extra text after closing quote */
    report_test(
        "parse_def rejects trailing text",
        parse_def(
            "FILE_OPEN INFO \"File opened\" EXTRA",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );

    /* Event ID too long */
    char small_ID[5];

    report_test(
        "parse_def rejects oversized event ID",
        parse_def(
            "LONG_EVENT INFO \"File opened\"",
            small_ID, sizeof(small_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );

    /* Message too long */
    char small_msg[5];

    report_test(
        "parse_def rejects oversized message",
        parse_def(
            "FILE_OPEN INFO \"Message too long\"",
            event_ID, sizeof(event_ID),
            &severity,
            small_msg, sizeof(small_msg)
        ) != 0
    );

    /* Message exactly fits */
    char exact_msg[6];

    report_test(
        "parse_def accepts message that exactly fits buffer",
        parse_def(
            "FILE_OPEN INFO \"Hello\"",
            event_ID, sizeof(event_ID),
            &severity,
            exact_msg, sizeof(exact_msg)
        ) == 0 &&
        strcmp(exact_msg, "Hello") == 0
    );

    /* Message one character too long */
    char too_small_msg[5];

    report_test(
        "parse_def rejects message one character too long",
        parse_def(
            "FILE_OPEN INFO \"Hello\"",
            event_ID, sizeof(event_ID),
            &severity,
            too_small_msg, sizeof(too_small_msg)
        ) != 0
    );

    /* Event ID exactly fits */
    char exact_ID[5];

    report_test(
        "parse_def accepts event ID that exactly fits buffer",
        parse_def(
            "TEST INFO \"Message\"",
            exact_ID, sizeof(exact_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) == 0 &&
        strcmp(exact_ID, "TEST") == 0
    );

    /* Empty definition */
    report_test(
        "parse_def rejects blank definition",
        parse_def(
            "",
            event_ID, sizeof(event_ID),
            &severity,
            event_msg, sizeof(event_msg)
        ) != 0
    );
}


/* =========================================
   TEST 4: parse_h_command()
   ========================================= */

void test_parse_h_command(void)
{
    int producers;
    int repetitions;
    char *reps_string;
    int result;

    /* Valid arguments */

    char *args1[] = {
        "loggen", "run", "-p", "4", "-n", "1000", NULL
    };

    producers = 1;
    repetitions = 1;
    reps_string = NULL;

    optind = 1;

    result = parse_h_command(
        6, args1,
        &producers, &repetitions, &reps_string
    );

    report_test(
        "parse_h_command accepts valid -p and -n",
        result == 0 &&
        producers == 4 &&
        repetitions == 1000 &&
        reps_string != NULL &&
        strcmp(reps_string, "1000") == 0
    );

    /* Options in reverse order */

    char *args2[] = {
        "loggen", "run", "-n", "50", "-p", "2", NULL
    };

    producers = 1;
    repetitions = 1;
    reps_string = NULL;

    optind = 1;

    result = parse_h_command(
        6, args2,
        &producers, &repetitions, &reps_string
    );

    report_test(
        "parse_h_command accepts reversed option order",
        result == 0 &&
        producers == 2 &&
        repetitions == 50
    );

    /* Missing -p: default producer count is 1 */

    char *args3[] = {
        "loggen", "run", "-n", "50", NULL
    };

    producers = 1;
    repetitions = 1;
    reps_string = NULL;

    optind = 1;

    result = parse_h_command(
        4, args3,
        &producers, &repetitions, &reps_string
    );

    report_test(
        "parse_h_command allows default producer count",
        result == 0 &&
        producers == 1 &&
        repetitions == 50
    );

    /* Missing -n: default repetitions is 1 */

    char *args4[] = {
        "loggen", "run", "-p", "2", NULL
    };

    producers = 1;
    repetitions = 1;
    reps_string = NULL;

    optind = 1;

    result = parse_h_command(
        4, args4,
        &producers, &repetitions, &reps_string
    );

    report_test(
        "parse_h_command allows default message count",
        result == 0 &&
        producers == 2 &&
        repetitions == 1 &&
        reps_string == NULL
    );

    /* Missing command */

    char *args5[] = {
        "loggen", NULL
    };

    producers = 1;
    repetitions = 1;
    reps_string = NULL;

    optind = 1;

    result = parse_h_command(
        1, args5,
        &producers, &repetitions, &reps_string
    );

    report_test(
        "parse_h_command rejects missing command",
        result != 0
    );

    /* Missing option value */

    char *args6[] = {
        "loggen", "run", "-p", NULL
    };

    producers = 1;
    repetitions = 1;
    reps_string = NULL;

    optind = 1;

    result = parse_h_command(
        3, args6,
        &producers, &repetitions, &reps_string
    );

    report_test(
        "parse_h_command rejects missing -p value",
        result != 0
    );

    /* Unknown option */

    char *args7[] = {
        "loggen", "run", "-x", NULL
    };

    producers = 1;
    repetitions = 1;
    reps_string = NULL;

    optind = 1;

    result = parse_h_command(
        3, args7,
        &producers, &repetitions, &reps_string
    );

    report_test(
        "parse_h_command rejects unknown option",
        result != 0
    );
}


/* =========================================
   MAIN TEST RUNNER
   ========================================= */

int main(void)
{
    printf("\n===== TEST 1: read_word() =====\n");
    test_read_word();

    printf("\n===== TEST 2: find_severity() =====\n");
    test_find_severity();

    printf("\n===== TEST 3: parse_def() =====\n");
    test_parse_def();

    printf("\n===== TEST 4: parse_h_command() =====\n");
    test_parse_h_command();

    printf("\n===== FINAL RESULTS =====\n");

    printf("Tests passed: %d/%d\n", passed, total);
    printf("Tests failed: %d\n", total - passed);

    return passed == total ? EXIT_SUCCESS : EXIT_FAILURE;
}
