#include "enums.h"
#include <cstddef>
#include <string>

#ifndef N_BODY_ARGUMENTSPARSER_H
#define N_BODY_ARGUMENTSPARSER_H


class ArgumentsParser {
public:
    ArgumentsParser(int argc, char *argv[]);
    Version getVersion();
    InitializationType getInitializationType();
    size_t getNumParticles();
    float getTimeStep();
    float getSquaredSoftening();
    bool isBenchmark();
    std::string getFilePath();
    std::string getSaveFileName();
    // COMP 535 additions
    bool isHeadless();                    // -headless : no window, just compute (cluster / benchmarks)
    unsigned long getMaxSteps();          // -steps N  : stop when the simulation reaches step N
    unsigned long getCheckpointEvery();   // -ckpt N   : save a checkpoint every N steps (0 = off)
private:
    Version version;
    InitializationType init;
    size_t numParticles;
    float timeStep;
    float squaredSoftening;
    std::string filePath;
    std::string saveFileName;
    bool headless = false;
    unsigned long maxSteps = 0;
    unsigned long checkpointEvery = 100;
};


#endif //N_BODY_ARGUMENTSPARSER_H
