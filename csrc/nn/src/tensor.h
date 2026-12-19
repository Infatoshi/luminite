#ifndef LUMINITE_NN_TENSOR_H
#define LUMINITE_NN_TENSOR_H

#include <stdint.h>

#define NN_MAX_DIMS 8

typedef struct {
    float* data;
    int64_t shape[NN_MAX_DIMS];
} FloatTensor;

typedef struct {
    unsigned char* data;
    int64_t shape[NN_MAX_DIMS];
} ByteTensor;

typedef struct {
    long* data;
    int64_t shape[NN_MAX_DIMS];
} LongTensor;

typedef struct {
    int* data;
    int64_t shape[NN_MAX_DIMS];
} IntTensor;

#ifdef __CUDACC__
#include "precision.h"

typedef struct {
    precision_t* data;
    int64_t shape[NN_MAX_DIMS];
} PrecisionTensor;
#endif

#endif // LUMINITE_NN_TENSOR_H
