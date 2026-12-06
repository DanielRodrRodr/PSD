#include "master.h"

int wrapRowMaster (int row, int worldHeight){
	int r = row % worldHeight;
	return (r < 0) ? (r + worldHeight) : r;
}

void packChunkWithHalos (unsigned short *world,
                         unsigned short *packBuf,
                         int startRow,
                         int numRows,
                         int worldWidth,
                         int worldHeight){

	int topRow = wrapRowMaster (startRow - 1, worldHeight);
	int bottomRow = wrapRowMaster (startRow + numRows, worldHeight);

	unsigned short *top = world + (topRow * worldWidth);
	unsigned short *area = world + (startRow * worldWidth);
	unsigned short *bottom = world + (bottomRow * worldWidth);

	memcpy (packBuf, top, (size_t)worldWidth * sizeof(unsigned short));
	memcpy (packBuf + worldWidth, area, (size_t)numRows * worldWidth * sizeof(unsigned short));
	memcpy (packBuf + (1 + numRows) * worldWidth, bottom, (size_t)worldWidth * sizeof(unsigned short));
}

void applyCataclysmIfNeeded (unsigned short *currentWorld,
                             unsigned short *newWorld,
                             int iter,
                             int worldWidth,
                             int worldHeight){

	if (ITER_CATACLYSM <= 0 || (iter % ITER_CATACLYSM) != 0){
		return;
	}

	if ((rand() % 100) >= PROB_CATACLYSM){
		return;
	}

	int midRow = worldHeight / 2;
	int midCol = worldWidth / 2;
	tCoordinate cell;

	for (int col=0; col<worldWidth; col++){
		cell.row = midRow;
		cell.col = col;
		setCellAt (&cell, currentWorld, worldWidth, CELL_CATACLYSM);
		setCellAt (&cell, newWorld, worldWidth, CELL_EMPTY);
	}

	for (int row=0; row<worldHeight; row++){
		cell.row = row;
		cell.col = midCol;
		setCellAt (&cell, currentWorld, worldWidth, CELL_CATACLYSM);
		setCellAt (&cell, newWorld, worldWidth, CELL_EMPTY);
	}

#if DEBUG_MASTER
	printf ("[MASTER] Cataclysm applied at iteration %d (row=%d, col=%d)\n", iter, midRow, midCol);
#endif
}

void renderMasterFrame (SDL_Window *window,
                        SDL_Renderer *renderer,
                        unsigned short *currentWorld,
                        unsigned short *newWorld,
                        int worldWidth,
                        int worldHeight,
                        int isLastIter,
                        const char *outputImage){

	SDL_SetRenderDrawColor (renderer, 0x00, 0x00, 0x00, 0x00);
	SDL_RenderClear (renderer);

	drawWorld (currentWorld, newWorld, renderer, 0, worldHeight - 1, worldWidth, worldHeight);

	SDL_RenderPresent (renderer);
	SDL_UpdateWindowSurface (window);

	if (isLastIter && outputImage != NULL){
		saveImage (renderer, (char *)outputImage, worldWidth * CELL_SIZE, worldHeight * CELL_SIZE);
	}
}

void runMaster (int size,
                int worldWidth,
                int worldHeight,
                int iterations,
                int stepMode,
                const char *outputImage,
                int isDynamic,
                int grainSize,
                SDL_Window *window,
                SDL_Renderer *renderer){

	int numWorkers = size - 1;
	size_t worldCells = (size_t)worldWidth * (size_t)worldHeight;

	unsigned short *currentWorld = (unsigned short *) malloc (worldCells * sizeof(unsigned short));
	unsigned short *newWorld = (unsigned short *) malloc (worldCells * sizeof(unsigned short));

	if (!currentWorld || !newWorld){
		fprintf (stderr, "Error allocating world buffers in master\n");
		MPI_Abort (MPI_COMM_WORLD, EXIT_FAILURE);
	}

	srand (SEED);
	initRandomWorld (currentWorld, worldWidth, worldHeight);
	clearWorld (newWorld, worldWidth, worldHeight);

	int maxRowsPerChunk = isDynamic ? grainSize : ((worldHeight + numWorkers - 1) / numWorkers);
	unsigned short *packBuf = (unsigned short *) malloc ((size_t)(maxRowsPerChunk + 2) * worldWidth * sizeof(unsigned short));

	if (!packBuf){
		fprintf (stderr, "Error allocating pack buffer in master\n");
		MPI_Abort (MPI_COMM_WORLD, EXIT_FAILURE);
	}

	for (int iter=0; iter<iterations; iter++){
		if (stepMode){
			printf ("Iteration %d/%d. Press Enter to continue...\n", iter, iterations);
			getchar ();
		}

		clearWorld (newWorld, worldWidth, worldHeight);

		if (!isDynamic){
			int baseRows = worldHeight / numWorkers;
			int remainder = worldHeight % numWorkers;
			int curRow = 0;

			for (int w=1; w<=numWorkers; w++){
				int rowsForW = baseRows + ((w - 1) < remainder ? 1 : 0);
				int meta[2] = {curRow, rowsForW};
				MPI_Send (meta, 2, MPI_INT, w, TAG_WORK_CHUNK, MPI_COMM_WORLD);

				if (rowsForW > 0){
					packChunkWithHalos (currentWorld, packBuf, curRow, rowsForW, worldWidth, worldHeight);
					MPI_Send (packBuf, (rowsForW + 2) * worldWidth, MPI_UNSIGNED_SHORT,
					          w, TAG_WORK_CHUNK, MPI_COMM_WORLD);
				}

				curRow += rowsForW;
			}

			curRow = 0;
			for (int w=1; w<=numWorkers; w++){
				int rowsForW = baseRows + ((w - 1) < remainder ? 1 : 0);
				if (rowsForW > 0){
					MPI_Recv (newWorld + (curRow * worldWidth), rowsForW * worldWidth,
					          MPI_UNSIGNED_SHORT, w, TAG_RESULT_CHUNK, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
				}
				curRow += rowsForW;
			}
		} else {
			int nextRow = 0;
			int activeWorkers = 0;

			for (int w=1; w<=numWorkers; w++){
				if (nextRow < worldHeight){
					int rowsToSend = worldHeight - nextRow;
					if (rowsToSend > grainSize) rowsToSend = grainSize;

					int meta[2] = {nextRow, rowsToSend};
					MPI_Send (meta, 2, MPI_INT, w, TAG_WORK_CHUNK, MPI_COMM_WORLD);

					packChunkWithHalos (currentWorld, packBuf, nextRow, rowsToSend, worldWidth, worldHeight);
					MPI_Send (packBuf, (rowsToSend + 2) * worldWidth, MPI_UNSIGNED_SHORT,
					          w, TAG_WORK_CHUNK, MPI_COMM_WORLD);

					nextRow += rowsToSend;
					activeWorkers++;
				} else {
					int stopMeta[2] = {0, 0};
					MPI_Send (stopMeta, 2, MPI_INT, w, TAG_NO_MORE_WORK, MPI_COMM_WORLD);
				}
			}

			while (activeWorkers > 0){
				int doneInfo[2];
				MPI_Status status;
				MPI_Recv (doneInfo, 2, MPI_INT, MPI_ANY_SOURCE, TAG_RESULT_CHUNK, MPI_COMM_WORLD, &status);

				int workerRank = status.MPI_SOURCE;
				int doneStart = doneInfo[0];
				int doneRows = doneInfo[1];

				MPI_Recv (newWorld + (doneStart * worldWidth), doneRows * worldWidth,
				          MPI_UNSIGNED_SHORT, workerRank, TAG_RESULT_CHUNK, MPI_COMM_WORLD, MPI_STATUS_IGNORE);

				if (nextRow < worldHeight){
					int rowsToSend = worldHeight - nextRow;
					if (rowsToSend > grainSize) rowsToSend = grainSize;

					int meta[2] = {nextRow, rowsToSend};
					MPI_Send (meta, 2, MPI_INT, workerRank, TAG_WORK_CHUNK, MPI_COMM_WORLD);

					packChunkWithHalos (currentWorld, packBuf, nextRow, rowsToSend, worldWidth, worldHeight);
					MPI_Send (packBuf, (rowsToSend + 2) * worldWidth, MPI_UNSIGNED_SHORT,
					          workerRank, TAG_WORK_CHUNK, MPI_COMM_WORLD);

					nextRow += rowsToSend;
				} else {
					int stopMeta[2] = {0, 0};
					MPI_Send (stopMeta, 2, MPI_INT, workerRank, TAG_NO_MORE_WORK, MPI_COMM_WORLD);
					activeWorkers--;
				}
			}
		}

		applyCataclysmIfNeeded (currentWorld, newWorld, iter, worldWidth, worldHeight);
		renderMasterFrame (window, renderer, currentWorld, newWorld, worldWidth, worldHeight,
		                   (iter == iterations - 1), outputImage);

		memcpy (currentWorld, newWorld, worldCells * sizeof(unsigned short));
	}

	int endSignal[2] = {END_PROCESSING, 0};
	for (int w=1; w<=numWorkers; w++){
		MPI_Send (endSignal, 2, MPI_INT, w, TAG_END_EXECUTION, MPI_COMM_WORLD);
	}

	free (packBuf);
	free (currentWorld);
	free (newWorld);
}