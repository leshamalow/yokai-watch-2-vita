#pragma once
// from here on, lines are written by a thread of their own; before, by the one that logs
void start_log_writer();
// returns once every line is written: before leaving
void flush_log();
