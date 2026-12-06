#ifndef MASTER_H
#define MASTER_H

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "graph.h"
#include "mpi.h"
#include "types.h"
#include "world.h"

// Enables/Disables the log messages from the master process
#define DEBUG_MASTER 0

// Probability that a cataclysm may occur [0-100] :(
#define PROB_CATACLYSM 100

// Number of iterations between two possible cataclysms
#define ITER_CATACLYSM 5

#define CELL_CATACLYSM 4

enum {
	TAG_WORK_CHUNK = 1,
	TAG_NO_MORE_WORK = 2,
	TAG_RESULT_CHUNK = 3,
	TAG_END_EXECUTION = 4
};

int wrapRowMaster (int row, int worldHeight);

void packChunkWithHalos (unsigned short *world, unsigned short *packBuf, int startRow, int numRows, int worldWidth, int worldHeight);


void applyCataclysmIfNeeded (unsigned short *currentWorld, unsigned short *newWorld, int iter, int worldWidth, int worldHeight);

void renderMasterFrame (SDL_Window *window, SDL_Renderer *renderer, unsigned short *currentWorld, unsigned short *newWorld, int worldWidth,int worldHeight,int isLastIter,const char *outputImage);

void runMaster (int size, int worldWidth, int worldHeight, int iterations, int stepMode, const char *outputImage, int isDynamic, int grainSize, SDL_Window *window, SDL_Renderer *renderer);

#endif
