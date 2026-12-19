#ifndef _PC_INIT_H_
#define _PC_INIT_H_

extern int init();
#if defined(__GNUC__) && defined(__ELF__)
__attribute__((visibility("hidden")))
#endif
extern int kill();

#endif /* _PC_INIT_H_ */
