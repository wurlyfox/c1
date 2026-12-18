#ifndef _PROTO_APR08_CONVERT_H_
#define _PROTO_APR08_CONVERT_H_

#include "common.h"
#include <ns.h>
#include "ns.h"

int Apr08NSDCheck(const uint8_t *data, size_t size);
int Apr08NSConvert(uint8_t **nsd, size_t nsd_size,
                   uint8_t **nsf, size_t nsf_size,
                   lid_t lid);
#endif
