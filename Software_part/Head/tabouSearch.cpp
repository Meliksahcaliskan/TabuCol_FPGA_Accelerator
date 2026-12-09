/*
 * tabouSearch.cpp -- Tabu search for graph colouring.
 *
 * Goal: colour the graph with `nbColors` colours so that no edge is "in conflict"
 * (an edge is in conflict when both of its endpoints have the same colour).
 *
 * Each iteration moves ONE node to a different colour. The move chosen is the one
 * that lowers the number of conflicting edges the most (or raises it the least).
 * The colour a node has just left becomes "tabu" for that node for some iterations,
 * so the search cannot immediately undo the move and cycle.
 *
 * Key data structures (one row per node):
 *   nbConflictingNeighbors[n]  number of neighbours of n that share n's colour
 *   conflictDelta[n][c]        change in the number of conflicting edges if n were
 *                              recoloured to c  (= neighbours coloured c
 *                                                 - neighbours sharing n's colour)
 *   tabuUntil[n][c]            n may NOT take colour c while iteration <= this value
 *   bestDelta[n]               smallest value in conflictDelta[n][*]
 *   bestDeltaColors[n][*]      the colours that reach bestDelta[n]
 *   nbBestDeltaColors[n]       how many colours are in bestDeltaColors[n]
 *
 * --------------------------------------------------------------------------------
 * RENAMED MEMBER VARIABLES -- the declarations in tabouSearch.h must be renamed
 * the same way, otherwise this file will not compile:
 *
 *   tConflicts            -> nbConflictingNeighbors
 *   tNewConflitsWithColor -> conflictDelta
 *   tTabou                -> tabuUntil
 *   tBestImprove          -> bestDelta
 *   tNbBestImprove        -> nbBestDeltaColors
 *   ttBestImproveColor    -> bestDeltaColors
 *   tNodeWithConflict     -> candidateNodes
 *   tNodeAdded            -> isCandidate
 *   nbNodeWithConflict    -> nbCandidateNodes
 *   tNbChanges            -> statNbMoves
 *   tNbConflicts          -> statSumConflicts
 *   tTotalBestImprove     -> statSumBestDelta
 *   nbLocalSearch         -> maxIterations
 *
 * Unchanged on purpose (used by other files / already clear): graph, nbColors,
 * currentSol, bestSol, nbIterations, randSeed, L, lambda, analyseBaseName,
 * all method names, and all members of Graph and Solution.
 * --------------------------------------------------------------------------------
 */

#include<iostream>
#include <stdlib.h>
#include <stdio.h>
#include<math.h>
#include "tabouSearch.h"

using namespace std;

TabouSearch::TabouSearch(){
  graph=NULL;
  conflictDelta=tabuUntil=bestDeltaColors=NULL;
  nbConflictingNeighbors=bestDelta=nbBestDeltaColors=candidateNodes=isCandidate=NULL;
  statNbMoves=NULL;
  statSumConflicts=NULL;
  statSumBestDelta=NULL;
  nbColors=nbCandidateNodes=-1;
}

TabouSearch::~TabouSearch(){
  // Tables are only allocated once buildTables() has set `graph`.
  if (graph) {
    int nbNodes=graph->nbSommets;
    delete[] nbConflictingNeighbors;
    delete[] statNbMoves;
    delete[] statSumConflicts;
    delete[] statSumBestDelta;

    for(int node=0; node<nbNodes; node++){
      delete[] conflictDelta[node];
    }
    delete[] conflictDelta;

    for(int node=0; node<nbNodes; node++){
      delete[] tabuUntil[node];
    }
    delete[] tabuUntil;

    // Optimisation 1: cache of each node's best move(s)
    delete[] bestDelta;
    delete[] nbBestDeltaColors;
    for (int node=0; node<nbNodes; node++) {
      delete[] bestDeltaColors[node];
    }
    delete[] bestDeltaColors;

    // Optimisation 2: list of candidate (conflicting) nodes
    delete[] candidateNodes;
    delete[] isCandidate;
  }
}


// Assignment does not copy the search state: it allocates fresh tables
// for the same graph and number of colours as `other`.
TabouSearch& TabouSearch::operator=(const TabouSearch& other){
  conflictDelta=tabuUntil=bestDeltaColors=NULL;
  nbConflictingNeighbors=bestDelta=nbBestDeltaColors=candidateNodes=isCandidate=NULL;

  if(other.graph)
    buildTables(other.graph, other.nbColors);
  return *this;
}

// Allocates every table for graph `gr` coloured with `nbColors` colours.
void TabouSearch::buildTables(Graph* gr, int nbColors){
  int nbNodes=gr->nbSommets;
  graph = gr;
  this->nbColors = nbColors;

  // Tabu search tables
  nbConflictingNeighbors = new int[nbNodes];

  // Statistics (only used when an analysis file name is given to compute())
  statNbMoves = new double[nbNodes];
  statSumConflicts = new double[nbNodes];
  statSumBestDelta = new double[nbNodes];

  conflictDelta = new int*[nbNodes];
  for(int node=0; node<nbNodes; node++){
    conflictDelta[node] = new int[nbColors];
  }

  tabuUntil = new int*[nbNodes];
  for(int node=0; node<nbNodes; node++){
    tabuUntil[node] = new int[nbColors];
  }

  currentSol=Solution(gr, nbColors);
  currentSol.computeConflicts(nbConflictingNeighbors);

  // Optimisation 1: cache of each node's best move(s)
  bestDelta = new int[nbNodes];          // best delta value
  nbBestDeltaColors = new int[nbNodes];
  bestDeltaColors = new int*[nbNodes];   // colours that reach the best delta
  for (int node=0; node<nbNodes; node++) {
    bestDeltaColors[node]=new int[nbColors];
  }

  // Optimisation 2: only scan nodes that are (or recently were) in conflict
  candidateNodes = new int[nbNodes];
  isCandidate = new int[nbNodes];

  initNbChanges();
}


// Resets the per-node statistics to zero.
void TabouSearch::initNbChanges(){
  int nbNodes=graph->nbSommets;
  for (int node=0; node<nbNodes; node++) {
    statNbMoves[node]=0.0;
    statSumConflicts[node]=0;
    statSumBestDelta[node]=0;
  }
}

// Prints how many times each node has been recoloured.
void TabouSearch::printNbChanges(){
  int nbNodes=graph->nbSommets;
  printf("\n");
  for (int node=0; node<nbNodes; node++) {
    printf("%4d ", (int)statNbMoves[node]);
  }
}


/*
 * Runs the tabu search starting from `sol`.
 *   maxIterations : maximum number of moves
 *   baseName      : if not empty, analysis data is appended to files starting with this name
 *   nbIter        : label written to the analysis file (outer iteration number of the caller)
 *   tBlockedNode  : optional; tBlockedNode[n] >= 0 forbids node n from taking that colour
 *                   for the whole run
 * On return, `sol` holds the best solution found. Returns true if it has no conflicts.
 */
bool TabouSearch::compute(Solution& sol, int maxIterations, string baseName, int nbIter, int *tBlockedNode){
  FILE *fitnessFile=NULL;
  this->maxIterations = maxIterations;

  analyseBaseName=baseName;
  if (baseName!="") {
    fitnessFile = fopen((baseName+"TabouFitness.xls").c_str(), "a");
    fprintf(fitnessFile, "\nIter%d ", nbIter);
  }

  bool found=false;
  currentSol=sol;
  // Start "best" with a value worse than any possible solution
  bestSol.nbEdgesConflict=bestSol.nbNodesConflict=graph->nbArretes+1;

  currentSol.computeConflicts(nbConflictingNeighbors);
  initTables();
  nbIterations=0;

  initNbChanges();

  // Blocked nodes: mark the forbidden colour as tabu until iteration maxIterations,
  // i.e. for the whole run. The value maxIterations is also used as a marker so
  // that the aspiration criterion (see determineBestImprove) cannot override it.
  if(tBlockedNode!=NULL) {
    for(int node=0; node<graph->nbSommets; node++) {
      if(tBlockedNode[node]>=0) {
        tabuUntil[node][tBlockedNode[node]]=maxIterations;
      }
    }
  }

  // Main loop: one move per iteration, stop early when there are no conflicts left
  for (int iter=0; iter<maxIterations && currentSol.nbEdgesConflict > 0 ; iter++) {
    determineBestImprove();
    // "<=" keeps the LAST best solution met; "<" would keep the FIRST one
    if (currentSol.nbEdgesConflict<=bestSol.nbEdgesConflict) {
      if (currentSol.nbEdgesConflict<bestSol.nbEdgesConflict)
        currentSol.nbIterationsFirst=nbIterations;   // iteration where this score was first reached
      bestSol = currentSol;
    }

    if (fitnessFile) { // analysis only
      fprintf(fitnessFile, "%d ", currentSol.nbEdgesConflict);
      updateAnalyseData();
    }
  }

  if (baseName!="") {
    fclose(fitnessFile);
    saveAnalyse();
  }

  if (bestSol.nbEdgesConflict==0)
    found=true;
  sol=bestSol;
  return found;
}

// Fills every table from scratch for currentSol.
void TabouSearch::initTables(){
  initNbChanges();

  int nbNodes=graph->nbSommets;
  // conflictDelta[n][c] = (neighbours of n coloured c) - (current conflicts of n)
  for (int node=0; node<nbNodes; node++) {
    int nbCurrentConflicts=nbConflictingNeighbors[node];
    for (int color=0; color<nbColors; color++) {
      conflictDelta[node][color]=-nbCurrentConflicts;
    }

    int nbNeighbors=graph->tVoisins[node].size();
    for (int k=0; k<nbNeighbors; k++) {
      conflictDelta[node][currentSol.tColor[graph->tVoisins[node][k]]]++;
    }
  }

  // No colour is tabu at the start
  for (int node=0; node<nbNodes; node++) {
    for (int color=0; color<nbColors; color++) {
      tabuUntil[node][color]=-1;
    }
  }

  // Optimisation 1: for each node, find the best delta and the colours that reach it
  for (int node=0; node<nbNodes; node++) {
    int best=graph->nbArretes+1;   // worse than any possible delta
    int nbBest=0;
    for (int color=0; color<nbColors; color++) {
      int delta=conflictDelta[node][color];
      if (delta<best){
        nbBest=0;                  // strictly better: restart the list
        best = delta;
      }

      if(delta<=best){
        bestDeltaColors[node][nbBest++]=color;
      }

    }
    bestDelta[node] = best;
    nbBestDeltaColors[node] = nbBest;
  }


  // Optimisation 2: build the list of nodes currently in conflict
  resetNodeWithConflict();
}

// Rebuilds the candidate list so it holds exactly the nodes currently in conflict.
void TabouSearch::resetNodeWithConflict(){
  nbCandidateNodes=0;
  for (int node=0; node<graph->nbSommets; node++)
    isCandidate[node]=0;

  for (int node=0; node<graph->nbSommets; node++){
    if(nbConflictingNeighbors[node]>0){
      candidateNodes[nbCandidateNodes++]=node;
      isCandidate[node]=1;
    }
  }
}

/*
 * Performs one iteration: picks the best allowed move (node, colour) and applies it.
 *
 * A move "node -> colour" is allowed when:
 *   - colour is not the node's current colour, and
 *   - colour is not tabu for that node, OR the move would give a better solution
 *     than the best found so far (aspiration criterion) -- except for colours
 *     blocked through tBlockedNode, which can never be overridden.
 * Ties between equally good moves are broken uniformly at random
 * (reservoir sampling: the k-th tied move replaces the current choice with probability 1/k).
 */
void TabouSearch::determineBestImprove(){
  nbIterations++;
  currentSol.nbIterations=nbIterations;

  int bestMoveDelta=graph->nbArretes+1;
  int bestNode=-1;
  int bestColor=-1;
  int nbTiedMoves=0;

  //    int start=rand()/(double)RAND_MAX * nbCandidateNodes; // start from a random node and keep the strict best
  //    for(int ind=0; ind<nbCandidateNodes; ind++){
  //        int node=candidateNodes[(start+ind)%nbCandidateNodes];
  for(int ind=0; ind<nbCandidateNodes; ind++){
    int node=candidateNodes[ind];

    // Only nodes still in conflict whose best delta can match or beat the current best
    if(nbConflictingNeighbors[node]>0 && bestDelta[node]<=bestMoveDelta){
      int currentColor = currentSol.tColor[node];
      int nodeBestDelta = bestDelta[node];
      int nodeNbBestColors = nbBestDeltaColors[node];
      int foundAllowedMove=0; // 1 if one of the node's cached best colours was allowed

      // Fast path: try only the colours that reach this node's best delta
      for (int k=0; k<nodeNbBestColors; k++) {
        int candidateColor=bestDeltaColors[node][k];

        if ((candidateColor!=currentColor) && ((tabuUntil[node][candidateColor]<nbIterations) || (((nodeBestDelta+currentSol.nbEdgesConflict) < bestSol.nbEdgesConflict) && (tabuUntil[node][candidateColor] != maxIterations))) ) {
          foundAllowedMove=1;
          if (nodeBestDelta < bestMoveDelta) {
            // Strictly better move: it becomes the only choice
            bestMoveDelta=nodeBestDelta;
            bestNode=node;
            bestColor=candidateColor;
            nbTiedMoves=1;
          }
          else{
            // Tie: keep the new move with probability 1/nbTiedMoves
            nbTiedMoves++;
            int randomIndex=(rand_r(&randSeed)/(double)RAND_MAX) * nbTiedMoves ;
            if(randomIndex==0){
              bestNode=node;
              bestColor=candidateColor;
            }
          }
        }
      }

      // Slow path: all of the node's best colours were forbidden, so scan every colour
      if (nodeBestDelta < bestMoveDelta && foundAllowedMove == 0) {
        for (int color=0; color<nbColors; color++) {
          int delta=conflictDelta[node][color];
          if((delta<bestMoveDelta) && (color!=currentColor) && ((tabuUntil[node][color]<nbIterations) || (((delta+currentSol.nbEdgesConflict) < bestSol.nbEdgesConflict) && (tabuUntil[node][color] != maxIterations))) ){
            // Strictly better move
            bestMoveDelta=delta;
            bestNode=node;
            bestColor=color;
            nbTiedMoves=1;
          }
          else if ((delta==bestMoveDelta) && (color!=currentColor) && ((tabuUntil[node][color]<nbIterations) || (((delta+currentSol.nbEdgesConflict) < bestSol.nbEdgesConflict) && (tabuUntil[node][color] != maxIterations))) ){
            // Tie: keep the new move with probability 1/nbTiedMoves
            nbTiedMoves++;
            int randomIndex=(rand_r(&randSeed)/(double)RAND_MAX) * nbTiedMoves ;
            if(randomIndex==0){
              bestMoveDelta=delta;
              bestNode=node;
              bestColor=color;
            }
          }
        }
      }
    }
  }
  if (bestNode>-1) {
    updateTables(bestNode, bestColor);
  }
}

/*
 * Applies the move "node -> newColor" and updates every table incrementally
 * (only the moved node and its neighbours are affected).
 */
void TabouSearch::updateTables(int node, int newColor){
  statNbMoves[node]++;
  int oldColor=currentSol.tColor[node];
  currentSol.tColor[node]=newColor;

  // Tabu tenure = current iteration + random part in [0, L] + lambda * (nodes in conflict).
  // The node may not go back to its old colour until then.
  int randomTenure=(rand_r(&randSeed)/(double)RAND_MAX) * L;

  tabuUntil[node][oldColor]=(int) (nbIterations + randomTenure + lambda*currentSol.nbNodesConflict);

  int nbNeighbors=graph->tVoisins[node].size();
  for (int k=0; k<nbNeighbors; k++) {
    int neighbor=graph->tVoisins[node][k];

    /// Effect of the move on this neighbour

    // Case 1: neighbour has the old colour -> the edge was in conflict and no longer is
    if (currentSol.tColor[neighbor] == oldColor) {
      nbConflictingNeighbors[neighbor]--;
      nbConflictingNeighbors[node]--;
      currentSol.nbEdgesConflict--;
      if (nbConflictingNeighbors[neighbor]==0) currentSol.nbNodesConflict--;
      if (nbConflictingNeighbors[node]==0) currentSol.nbNodesConflict--;

      // One fewer current conflict -> every delta of both nodes goes up by 1
      for(int color=0; color<nbColors; color++){
        conflictDelta[neighbor][color]++;
        conflictDelta[node][color]++;
      }
      bestDelta[neighbor]++;
      bestDelta[node]++;
    }
    // Case 2: neighbour has the new colour -> the edge is now in conflict
    else if (currentSol.tColor[neighbor] == newColor) {
      nbConflictingNeighbors[neighbor]++;
      nbConflictingNeighbors[node]++;
      currentSol.nbEdgesConflict++;
      // A node that just entered conflict is added to the candidate list (if not already there)
      if (nbConflictingNeighbors[neighbor]==1){
        currentSol.nbNodesConflict++;
        if (isCandidate[neighbor]!=1) {
          isCandidate[neighbor]=1;
          candidateNodes[nbCandidateNodes++]=neighbor;
        }
      }
      if (nbConflictingNeighbors[node]==1){
        currentSol.nbNodesConflict++;
        if (isCandidate[node]!=1) {
          isCandidate[node]=1;
          candidateNodes[nbCandidateNodes++]=node;
        }
      }
      // One more current conflict -> every delta of both nodes goes down by 1
      for(int color=0; color<nbColors; color++){
        conflictDelta[neighbor][color]--;
        conflictDelta[node][color]--;
      }
      bestDelta[neighbor]--;
      bestDelta[node]--;
    }

    // The neighbour now has one fewer neighbour with oldColor and one more with newColor
    conflictDelta[neighbor][oldColor]--;
    conflictDelta[neighbor][newColor]++;

    /////////////////////
    //// Keep the neighbour's cached best move(s) up to date
    int neighborBestDelta=bestDelta[neighbor];

    // oldColor became cheaper for the neighbour: it may now be the best, or tie with the best
    if (conflictDelta[neighbor][oldColor] < neighborBestDelta) {
      bestDelta[neighbor]--;
      bestDeltaColors[neighbor][0] = oldColor;
      nbBestDeltaColors[neighbor] = 1;
    }
    else if(conflictDelta[neighbor][oldColor] == neighborBestDelta){
      bestDeltaColors[neighbor][nbBestDeltaColors[neighbor]] = oldColor;
      nbBestDeltaColors[neighbor]++;
    }

    // newColor became more expensive: if it was one of the best colours, update the cache
    if ( (conflictDelta[neighbor][newColor]-1) == neighborBestDelta) {
      int nbBest=nbBestDeltaColors[neighbor];
      if (nbBest>1) {
        // Other colours still reach the best delta: just remove newColor from the list
        nbBestDeltaColors[neighbor]--;
        int pos, found=0;
        for (pos=0; found!=1; pos++) {   // on exit, pos = index of newColor + 1
          if (bestDeltaColors[neighbor][pos] == newColor)
            found=1;
        }

        // Shift the following colours one place to the left
        for (pos=pos; pos<nbBest; pos++) {
          bestDeltaColors[neighbor][pos-1] = bestDeltaColors[neighbor][pos];
        }
      }
      else {
        // newColor was the only best colour: recompute the neighbour's best move from scratch
        int nbBestColors=0;
        int best=graph->nbArretes+1;
        for (int color=0; color<nbColors; color++) {
          int delta=conflictDelta[neighbor][color];
          if (delta<best) {
            best=delta;
            bestDeltaColors[neighbor][0] = color;
            nbBestColors=1;
          }
          else if(delta==best){
            bestDeltaColors[neighbor][nbBestColors] = color;
            nbBestColors++;
          }
        }
        bestDelta[neighbor] = best;
        nbBestDeltaColors[neighbor] = nbBestColors;
      }
    }
  }


  // Nodes are added to the candidate list but never removed between resets,
  // so every 100 iterations (arbitrary) the list is rebuilt from scratch.
  if (nbIterations % 100 == 0) {
    resetNodeWithConflict();
  }
}

// Accumulates per-node statistics after each iteration (analysis only).
void TabouSearch::updateAnalyseData(){
  int nbNodes=graph->nbSommets;
  for (int node=0; node<nbNodes; node++) {
    statSumConflicts[node]+=nbConflictingNeighbors[node];
    statSumBestDelta[node]+=bestDelta[node];
  }
}

// Appends the per-node statistics to three analysis files (one line per run).
void TabouSearch::saveAnalyse(){
  FILE *f=NULL;
  int nbNodes=graph->nbSommets;

  //// Number of times each node was recoloured
  f = fopen((analyseBaseName+"NbChanges.xls").c_str(), "a");
  for (int node=0; node<nbNodes; node++) {
    fprintf(f, "%d ", (int)statNbMoves[node]);
  }
  fprintf(f, "\n");
  fclose(f);

  //// Sum over iterations of each node's number of conflicts
  f = fopen((analyseBaseName+"NbConflicts.xls").c_str(), "a");
  for (int node=0; node<nbNodes; node++) {
    fprintf(f, "%d ", (int)statSumConflicts[node]);
  }
  fprintf(f, "\n");
  fclose(f);

  //// Sum over iterations of each node's best delta
  f = fopen((analyseBaseName+"BestImprove.xls").c_str(), "a");
  for (int node=0; node<nbNodes; node++) {
    fprintf(f, "%d ", (int)statSumBestDelta[node]);
  }
  fprintf(f, "\n");
  fclose(f);
}
