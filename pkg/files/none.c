// No dialog on Linux yet: ask gives 0.
#include <stddef.h>
#include <stdint.h>
uint64_t ofl_ask(const uint8_t *title,size_t n,const uint8_t *kinds,size_t m) { (void)title;(void)n;(void)kinds;(void)m;return 0; }
int64_t ofl_answer(uint64_t ticket,uint8_t *path,size_t room) { (void)ticket;(void)path;(void)room;return -1; }
void ofl_forget(uint64_t ticket) { (void)ticket; }
