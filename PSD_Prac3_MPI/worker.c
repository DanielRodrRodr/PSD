#include "worker.h"

int countLiveNeighbors (unsigned short *bufWithHalos,
                        int localRowIdx,
                        int col,
                        int totalBufRows,
                        int worldWidth){

	int live = 0;
	tCoordinate center, left, right, up, down, neighbor;

	center.row = localRowIdx;
	center.col = col;

	getCellLeft (&center, worldWidth, &left);
	getCellRight (&center, worldWidth, &right);

	int rowCandidates[3];
	rowCandidates[0] = (localRowIdx > 0) ? (localRowIdx - 1) : (totalBufRows - 1);
	rowCandidates[1] = localRowIdx;
	rowCandidates[2] = (localRowIdx < totalBufRows - 1) ? (localRowIdx + 1) : 0;

	int colCandidates[3] = {left.col, center.col, right.col};

	for (int rIdx=0; rIdx<3; rIdx++){
		for (int cIdx=0; cIdx<3; cIdx++){
			if (rIdx == 1 && cIdx == 1) continue;

			neighbor.row = rowCandidates[rIdx];
			neighbor.col = colCandidates[cIdx];

			unsigned short val = getCellAtWorld (&neighbor, bufWithHalos, worldWidth);
			if (val == CELL_LIVE || val == CELL_DEAD){
				live++;
			}
		}
	}

	(void)up;
	(void)down;
	return live;
}

void computeAreaNextState (unsigned short *recvBuf,
                           unsigned short *outArea,
                           int numRows,
                           int worldWidth){

	int totalBufRows = numRows + 2;
	tCoordinate bufCoord, outCoord;

	for (int r=0; r<numRows; r++){
		for (int c=0; c<worldWidth; c++){
			int neighbors = countLiveNeighbors (recvBuf, r + 1, c, totalBufRows, worldWidth);

			if (neighbors == 0){
				calculateLonelyCell ();
			}

			bufCoord.row = r + 1;
			bufCoord.col = c;
			unsigned short current = getCellAtWorld (&bufCoord, recvBuf, worldWidth);

			int isAlive = (current == CELL_LIVE || current == CELL_DEAD);
			unsigned short nextState;

			if (isAlive){
				nextState = (neighbors == 2 || neighbors == 3) ? CELL_LIVE : CELL_DEAD;
			} else {
				nextState = (neighbors == 3) ? CELL_NEW : CELL_EMPTY;
			}

			outCoord.row = r;
			outCoord.col = c;
			setCellAt (&outCoord, outArea, worldWidth, nextState);
		}
	}
}

void runWorker (int worldWidth,
                int iterations,
                int isDynamic,
                int grainSize){

	int maxRows = (isDynamic && grainSize > 0) ? grainSize : 1;
	size_t bufCapacity = (size_t)(maxRows + 2) * (size_t)worldWidth;

	unsigned short *recvBuf = (unsigned short *) malloc (bufCapacity * sizeof(unsigned short));
	unsigned short *outArea = (unsigned short *) malloc ((size_t)maxRows * (size_t)worldWidth * sizeof(unsigned short));

	if (!recvBuf || !outArea){
		fprintf (stderr, "Error allocating buffers in worker\n");
		MPI_Abort (MPI_COMM_WORLD, EXIT_FAILURE);
	}

	for (int iter=0; iter<iterations; iter++){
		while (1){
			int meta[2];
			MPI_Status status;
			MPI_Recv (meta, 2, MPI_INT, MASTER, MPI_ANY_TAG, MPI_COMM_WORLD, &status);

			if (status.MPI_TAG == TAG_END_EXECUTION || meta[0] == END_PROCESSING){
				free (recvBuf);
				free (outArea);
				return;
			}

			if (status.MPI_TAG == TAG_NO_MORE_WORK || meta[1] <= 0){
				break;
			}

			int startRow = meta[0];
			int numRows = meta[1];

			if (numRows > maxRows){
				maxRows = numRows;
				unsigned short *tmpRecv = (unsigned short *) realloc (recvBuf, (size_t)(maxRows + 2) * worldWidth * sizeof(unsigned short));
				unsigned short *tmpOut = (unsigned short *) realloc (outArea, (size_t)maxRows * worldWidth * sizeof(unsigned short));
				if (!tmpRecv || !tmpOut){
					fprintf (stderr, "Error reallocating buffers in worker\n");
					MPI_Abort (MPI_COMM_WORLD, EXIT_FAILURE);
				}
				recvBuf = tmpRecv;
				outArea = tmpOut;
			}

			MPI_Recv (recvBuf, (numRows + 2) * worldWidth, MPI_UNSIGNED_SHORT,
			          MASTER, TAG_WORK_CHUNK, MPI_COMM_WORLD, MPI_STATUS_IGNORE);

			computeAreaNextState (recvBuf, outArea, numRows, worldWidth);

#if DEBUG_WORKER
			printf ("[WORKER] Iter %d processed rows [%d..%d]\n", iter, startRow, startRow + numRows - 1);
#endif

			if (isDynamic){
				int doneInfo[2] = {startRow, numRows};
				MPI_Send (doneInfo, 2, MPI_INT, MASTER, TAG_RESULT_CHUNK, MPI_COMM_WORLD);
			}

			MPI_Send (outArea, numRows * worldWidth, MPI_UNSIGNED_SHORT,
			          MASTER, TAG_RESULT_CHUNK, MPI_COMM_WORLD);
		}
	}

	int endMeta[2];
	MPI_Recv (endMeta, 2, MPI_INT, MASTER, MPI_ANY_TAG, MPI_COMM_WORLD, MPI_STATUS_IGNORE);

	free (recvBuf);
	free (outArea);
}