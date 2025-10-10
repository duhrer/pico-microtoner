#ifndef _MULTITIMBRAL_H_
#define _MULTITIMBRAL_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include "state.h"

bool is_a_factor_of_twelve(int);

void multitimbral_bend(struct state*);

#ifdef __cplusplus
}
#endif

#endif /* _MULTITIMBRAL_H_ */