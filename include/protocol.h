/* protocol.h - every command is one line of text ("SET name Aziz\n"),
   and every reply is one line of text ("OK\n") */
#ifndef PROTOCOL_H
#define PROTOCOL_H

/* Reads one line (without '\n'). Returns its length, -1 if the other side
   closed, or LINE_SIZE if the line was too long (the rest is skipped). */
int read_line(int sock, char *line, int size);

/* Sends text + '\n'. Returns 0 if ok, -1 on error. */
int send_line(int sock, const char *text);

/* Splits a line into words (changes line). Returns the number of words. */
int split_words(char *line, char *words[], int max_words);

#endif
