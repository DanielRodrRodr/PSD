#ifndef WORKER_H
#define WORKER_H

#include <stdio.h>
#include <stdlib.h>
#include "mpi.h"
#include "types.h"
#include "world.h"

// Enables/Disables the log messages from worker processes
#define DEBUG_WORKER 0

#define TAG_WORK_CHUNK 1
#define TAG_NO_MORE_WORK 2
#define TAG_RESULT_CHUNK 3
#define TAG_END_EXECUTION 4

int countLiveNeighbors (unsigned short *bufWithHalos, int localRowIdx, int col, int totalBufRows, int worldWidth);

void computeAreaNextState (unsigned short *recvBuf, unsigned short *outArea, int numRows, int worldWidth);

void runWorker (int worldWidth, int iterations, int isDynamic, int grainSize);

#endif
