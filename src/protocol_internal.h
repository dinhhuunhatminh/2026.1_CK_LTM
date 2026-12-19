#ifndef GARDEN_PROTOCOL_INTERNAL_H
#define GARDEN_PROTOCOL_INTERNAL_H

#include "protocol.h"

#define PROTO_RAW_TOKENS (PROTO_MAX_ARGS + 3)

int proto_parse_positive_int(const char *text, int max_value, int *value);
int proto_split_tokens(const char *line, char tokens[PROTO_RAW_TOKENS][PROTO_MAX_ARG]);

#endif
