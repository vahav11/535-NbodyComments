#include "ArgumentsParser.h"
#include <iostream>
#include <mpi.h>

ArgumentsParser::ArgumentsParser(int argc, char *argv[]) {
    // Default values
    this->version = Version::PP_CPU_SEQUENTIAL;
    this->numParticles = 100;
    this->init = InitializationType::GALAXY;
    this->timeStep = .001f;
    this->squaredSoftening = .0935f;

    // Only rank 0 prints the banner (otherwise every MPI rank prints it again).
    int rank = 0;
    int mpiReady = 0;
    MPI_Initialized(&mpiReady);
    if (mpiReady) MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    std::ostream nullStream(nullptr);
    std::ostream &out = (rank == 0) ? std::cout : nullStream;

    out << "============================================ \n\n";
    out << "Usage: " << argv[0] << " [-v version] [-n numParticles] [-i init] [-t timeStep] [-s squaredSoftening] [-f filePath]\n";
    out << "Alternative usage: " << argv[0] << " [-version version] [-n numParticles] [-init init] [-time-step timeStep] [-softening squaredSoftening] [-file filePath] \n";
    out << "Default: " << argv[0] << " -v 1 -n 100 -i 2 -t 0.00004\n\n";

    out << "Available versions: \n";
    out << "-v 1 (Particle-Particle algorithm CPU sequential)\n";
    out << "-v 2 (Particle-Particle algorithm CPU parallel)\n";
    out << "-v 3 (Particle-Particle algorithm GPU parallel)\n";
    out << "-v 4 (Optimized version 3. GPU parallel Fast N-body Particle-Particle)\n";
    out << "-v 5 Barnes-Hut CPU Sequential\n";
    out << "-v 6 Barnes-Hut CPU Parallel\n";
    out << "-v 7 Barnes-Hut GPU Parallel (Full GPU implementation)\n\n";
    out << "-v 8 535 implementation of this \n\n";

    out << "Number of particles: \n";
    out << "-n (Any positive number)\n\n";

    out << "Available initializations: \n";
    out << "-i 1 (Particles form a CUBE) \n";
    out << "-i 2 (Particles form a DISK) \n";
    out << "-i 3 (Particles form a equilateral TRIANGLE, have equal masses and 0 velocity)\n";
    out << "-i 4 (Particles form a SPHERE (Only the surface))\n";
    out << "-i 5 (Particles form a BALL)\n";
    out << "-i 6 (Particles form a CUBE (Only the surface))\n\n";

    out << "File initialization: \n";
    out << "-f path/to/initialization/file \n\n";


    out << "Time step: \n";
    out << "-t (Any positive decimal number)\n\n";

    out << "Squared softening: \n";
    out << "-s (Any positive decimal number)\n\n";

    out << "COMP 535 options: \n";
    out << "-headless   (no window: compute only, for the cluster and benchmarks. CPU versions only)\n";
    out << "-steps N    (stop when the simulation reaches step N; also starts unpaused)\n";
    out << "-ckpt N     (save checkpoint.txt every N steps, default 100, 0 = off)\n";
    out << "Resume after a crash: add  -f checkpoint.txt   (env variable CHECKPOINT_DIR = folder it is saved in)\n\n";

    out << "============================================ \n\n";

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if ((arg == "-version" || arg == "-v") && i + 1 < argc) {
            int value = std::stoi(argv[i + 1]);
            if (value >= static_cast<int>(Version::PP_CPU_SEQUENTIAL) &&
                value <= static_cast<int>(Version::GROUP_PROJECT_535)) {
                this->version = static_cast<Version>(value);
            } else {
                std::cerr << "Invalid version\n";
                exit(EXIT_FAILURE);
            }
            i++;
        } else if (arg == "-headless") {
            this->headless = true;
        } else if (arg == "-steps" && i + 1 < argc) {
            this->maxSteps = std::stoul(argv[i + 1]);
            i++;
        } else if (arg == "-ckpt" && i + 1 < argc) {
            this->checkpointEvery = std::stoul(argv[i + 1]);
            i++;
        } else if (arg == "-n" && i + 1 < argc) {
            int value = std::stoi(argv[i + 1]);
            if (value > 0) {
                this->numParticles = value;
            } else {
                std::cerr << "Invalid number of particles\n";
                exit(EXIT_FAILURE);
            }
            i++;
        } else if ((arg == "-init" || arg == "-i") && i + 1 < argc) {
            int value = std::stoi(argv[i + 1]);
            if (value >= static_cast<int>(InitializationType::CUBE) &&
                value <= static_cast<int>(InitializationType::CUBE_SURFACE)) {
                this->init = static_cast<InitializationType>(value);
            } else {
                std::cerr << "Invalid initialization type\n";
                exit(EXIT_FAILURE);
            }
            i++;
        }
       
        else if ((arg == "-time-step" || arg == "-t") && i + 1 < argc) {
            this->timeStep = std::stof(argv[i+1]);
            i++;
        }
        else if ((arg == "-softening" || arg == "-s") && i + 1 < argc) {
            this->squaredSoftening = std::stof(argv[i+1]);
            i++;
        }
        else if ((arg == "-file" || arg == "-f") && i + 1 < argc) {
            filePath = argv[i + 1];
            i++;
            this->init = static_cast<InitializationType>(7);
            // (No early return any more, so flags AFTER -f still work.)
        }
       
        else {
            std::cerr << "Usage: " << argv[0] << " [-v version] [-n numParticles] [-i init] [-t timeStep] [-s squaredSoftening] [-f filePath] [-headless] [-steps N] [-ckpt N]\n";
            std::cerr << "Alternative usage: " << argv[0] << " [-version version] [-n numParticles] [-init init] [-time-step timeStep] [-softening squaredSoftening] [-file filePath] \n";
            exit(EXIT_FAILURE);
        }
    }

    out << "------------------------------------ \n\n";
    out << "Now using: \n\n";
    out << "Version: " << version << "\n";
    if (filePath.empty()) {
        out << "Num particles: " << numParticles << "\n";
        out << "Init: " << init << '\n';
    } else {
        out << "File initialization: " << filePath << "\n";
    }
    out << "Time step: " << timeStep << '\n';
    out << "Squared softening: " << squaredSoftening << "\n";
    out << "Headless: " << (headless ? "yes" : "no") << "\n";
    out << "Stop at step: " << (maxSteps > 0 ? std::to_string(maxSteps) : std::string("never (close the window)")) << "\n";
    out << "Checkpoint every: " << (checkpointEvery > 0 ? std::to_string(checkpointEvery) + " steps" : std::string("off")) << "\n\n";
    out << "------------------------------------ \n\n";
}

Version ArgumentsParser::getVersion() {
    return this->version;
}

std::string ArgumentsParser::getSaveFileName() {
    return saveFileName;
}

InitializationType ArgumentsParser::getInitializationType() {
    return this->init;
}

size_t ArgumentsParser::getNumParticles() {
    return this->numParticles;
}

float ArgumentsParser::getTimeStep() {
    return this->timeStep;
}

float ArgumentsParser::getSquaredSoftening() {
    return this->squaredSoftening;
}



std::string ArgumentsParser::getFilePath() {
    return this->filePath;
}

bool ArgumentsParser::isHeadless() {
    return this->headless;
}

unsigned long ArgumentsParser::getMaxSteps() {
    return this->maxSteps;
}

unsigned long ArgumentsParser::getCheckpointEvery() {
    return this->checkpointEvery;
}
