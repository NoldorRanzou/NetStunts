#ifndef STUNTS_NET_CONSOLE_H
#define STUNTS_NET_CONSOLE_H

#include <string>

/* The lines that somebody writes in the window of a dedicated server. Reading
 * never waits. */
void net_console_open();
bool net_console_read(std::string *line);

/* Write a line with the time, on the screen and in a file. */
void net_console_write(const std::string &line);
/* The lines go also to this file, after what it already has. A very long file
 * changes its name first, and replaces the previous old one. */
void net_console_log_to(const std::string &path);

#endif
