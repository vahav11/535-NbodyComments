#include <mpi.h>
#include <omp.h>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include "ArgumentsParser.h"

#include "ParticleSystemCubeInitializer.h"
#include "ParticleSystemGalaxyInitializer.h"
#include "ParticleSystemLagrange.h"
#include "ParticleSystemSphere.h"
#include "ParticleSystemBall.h"
#include "ParticleSystemCubeSurface.h"
#include "ParticleSystemFile.h"

#include "ParticleSolverCPUSequential.h"
#include "ParticleSolverCPUParallel.h"
#include "ParticleSolverGPU.h"
#include "ParticleSolverBHutCPUSeq.h"
#include "ParticleSolverBHutCPUParallel.h"
#include "ParticleSolverBHutGPU.h"

// Version added for 535 project
#include "ParticleSolver535.h"

#include "WindowInputManager.h"

void freshStart(){
    const char *dirEnv = std::getenv("CHECKPOINT_DIR");
    const std::string checkPath = (dirEnv ? std::string(dirEnv) + "/" : std::string("")) + "checkpoint.txt";
    const std::string checkTmpPath = (dirEnv ? std::string(dirEnv) + "/" : std::string("")) + "checkpoint.tmp";
    std::remove(checkPath.c_str());
    std::remove(checkTmpPath.c_str());
}

namespace {

bool isGpuVersion(Version v) {
    return v == Version::PP_GPU_PARALLEL || v == Version::PP_GPU_OPTIMIZED || v == Version::BARNES_HUT_GPU_PARALLEL;
}

std::unique_ptr<ParticleSystemInitializer> makeInitializer(ArgumentsParser &args) {
    switch (args.getInitializationType()) {
        case InitializationType::GALAXY:       return std::make_unique<ParticleSystemGalaxyInitializer>(args.getNumParticles());
        case InitializationType::CUBE:         return std::make_unique<ParticleSystemCubeInitializer>(args.getNumParticles());
        case InitializationType::LAGRANGE:     return std::make_unique<ParticleSystemLagrange>();
        case InitializationType::SPHERE:       return std::make_unique<ParticleSystemSphere>(args.getNumParticles());
        case InitializationType::BALL:         return std::make_unique<ParticleSystemBall>(args.getNumParticles());
        case InitializationType::CUBE_SURFACE: return std::make_unique<ParticleSystemCubeSurface>(args.getNumParticles());
        case InitializationType::SYSTEM_FILE:  return std::make_unique<ParticleSystemFile>(args.getFilePath());
        default:                               return nullptr;
    }
}

std::unique_ptr<ParticleSolver> makeSolver(ArgumentsParser &args) {
    // The GPU solvers take non-const string references, so these must be named variables.
    std::string positionsCalculatorPath = "../src/shaders/ComputeShaders/updateParticles.glsl";
    std::string forceCalculatorPath;
    const float dt = args.getTimeStep();
    const float soft = args.getSquaredSoftening();

    switch (args.getVersion()) {
        case Version::PP_CPU_SEQUENTIAL:
            return std::make_unique<ParticleSolverCPUSequential>(dt, soft);
        case Version::PP_CPU_PARALLEL:
            return std::make_unique<ParticleSolverCPUParallel>(dt, soft);
        case Version::PP_GPU_PARALLEL:
            forceCalculatorPath = "../src/shaders/ComputeShaders/forceCalculation.glsl";
            return std::make_unique<ParticleSolverGPU>(dt, soft, positionsCalculatorPath, forceCalculatorPath);
        case Version::PP_GPU_OPTIMIZED:
            forceCalculatorPath = "../src/shaders/ComputeShaders/forceCalculationOptimized.glsl";
            return std::make_unique<ParticleSolverGPU>(320.0, dt, soft, positionsCalculatorPath, forceCalculatorPath);
        case Version::BARNES_HUT_CPU_SEQ:
            return std::make_unique<ParticleSolverBHutCPUSeq>(dt, soft, args.getNumParticles());
        case Version::BARNES_HUT_CPU_PARALLEL:
            return std::make_unique<ParticleSolverBHutCPUParallel>(dt, soft, args.getNumParticles());
        case Version::BARNES_HUT_GPU_PARALLEL:
            forceCalculatorPath = "../src/shaders/ComputeShaders/forceCalcuBarnesHut.glsl";
            return std::make_unique<ParticleSolverBHutGPU>(dt, soft, args.getNumParticles(), positionsCalculatorPath, forceCalculatorPath);
        case Version::GROUP_PROJECT_535:
            return std::make_unique<ParticleSolver535>(dt, soft);
        default:
            return nullptr;
    }
}

std::shared_ptr<ParticleSimulation> makeSimulation(ArgumentsParser &args, glm::vec3 worldDim, glm::vec2 windowDim) {
    auto initializer = makeInitializer(args);
    auto solver = makeSolver(args);
    if (!initializer || !solver) return nullptr;
    auto simulation = std::make_shared<ParticleSimulation>(std::move(initializer), std::move(solver), worldDim, windowDim);
    simulation->setCheckpointEvery(args.getCheckpointEvery());
    return simulation;
}

// A checkpoint ends with a "Step: N" line. Returns 0 if the file has none.
unsigned long readCheckpointStep(const std::string &path) {
    std::ifstream in(path);
    std::string line;
    unsigned long step = 0;
    while (std::getline(in, line)) {
        if (line.rfind("Step: ", 0) == 0) step = std::stoul(line.substr(6));
    }
    return step;
}

// MPI worker ranks (1, 2, 3...) in window mode: no window, just do the same steps as rank 0.
// This matches the MPI_Bcast of {running, paused} that RenderLoop::runLoop does on rank 0.
void followRankZero(ParticleSimulation &simulation) {
    int state[2] = {1, 1};
    while (true) {
        MPI_Bcast(state, 2, MPI_INT, 0, MPI_COMM_WORLD);
        if (!state[0]) break;
        if (!state[1]) simulation.update();
    }
}

// -headless: no window at all. Runs to -steps, times it, and appends one line to results.csv.
int runHeadless(ArgumentsParser &args, int rank, int worldSize, glm::vec3 worldDim, glm::vec2 windowDim) {
    if (isGpuVersion(args.getVersion())) {
        if (rank == 0) std::cerr << "-headless only works with CPU versions (-v 1, 2, 5, 6, 8).\n";
        return EXIT_FAILURE;
    }
    ParticleSystem::headless = true;
    auto simulation = makeSimulation(args, worldDim, windowDim);
    if (!simulation) {
        if (rank == 0) std::cerr << "Could not set up the simulation (bad -v or -i?).\n";
        return EXIT_FAILURE;
    }

    const unsigned long startStep = args.getFilePath().empty() ? 0 : readCheckpointStep(args.getFilePath());
    const unsigned long targetStep = args.getMaxSteps() > 0 ? args.getMaxSteps() : 1000;
    simulation->setStepCount(startStep);
    const int threads = omp_get_max_threads();

    if (rank == 0) {
        if (startStep > 0) std::cout << "Resuming from checkpoint at step " << startStep << std::endl;
        std::cout << "[headless] v" << static_cast<int>(args.getVersion()) << " | " << worldSize << " MPI rank(s) x "
                  << threads << " OpenMP thread(s) | " << simulation->getNumParticles() << " particles | run to step "
                  << targetStep << std::endl;
    }

    MPI_Barrier(MPI_COMM_WORLD);
    const double t0 = MPI_Wtime();
    while (simulation->getStepCount() < targetStep) {
        simulation->update();
    }
    MPI_Barrier(MPI_COMM_WORLD);
    const double seconds = MPI_Wtime() - t0;

    // Save the final state too (unless the last step already did, or checkpoints are off).
    const unsigned long every = args.getCheckpointEvery();
    if (every > 0 && simulation->getStepCount() > startStep && simulation->getStepCount() % every != 0) {
        simulation->saveCheckpoint();
    }

    if (rank == 0) {
        const unsigned long stepsRun = (targetStep > startStep) ? targetStep - startStep : 0;
        const double stepsPerSecond = seconds > 0 ? stepsRun / seconds : 0.0;
        std::cout << "[headless] done: " << stepsRun << " steps in " << seconds << " s = " << stepsPerSecond
                  << " steps/s (checkpoints took " << simulation->getCheckpointSeconds() << " s)" << std::endl;

        const char *dirEnv = std::getenv("CHECKPOINT_DIR");
        const std::string csvPath = (dirEnv ? std::string(dirEnv) + "/" : std::string("")) + "results.csv";
        const bool newFile = !std::ifstream(csvPath).good();
        std::ofstream csv(csvPath, std::ios::app);
        if (newFile) csv << "version,mpi_ranks,omp_threads,particles,steps,seconds,steps_per_sec,checkpoint_seconds\n";
        csv << static_cast<int>(args.getVersion()) << "," << worldSize << "," << threads << ","
            << simulation->getNumParticles() << "," << stepsRun << "," << seconds << "," << stepsPerSecond << ","
            << simulation->getCheckpointSeconds() << "\n";
        if (csv) std::cout << "[headless] added a line to " << csvPath << std::endl;
    }
    freshStart();
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    int provided = MPI_THREAD_SINGLE;
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);

    int rank = 0;
    int world_size = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &world_size);

    ArgumentsParser args(argc, argv);

    glm::vec3 worldDimensions(5.f);
    glm::vec2 windowDim(1300, 750);

    // ---- Headless: no window anywhere (Kubernetes, benchmarks, profiling) ----
    if (args.isHeadless()) {
        const int code = runHeadless(args, rank, world_size, worldDimensions, windowDim);
        MPI_Finalize();
        return code;
    }

    // ---- Window mode ----
    if (isGpuVersion(args.getVersion()) && world_size > 1) {
        if (rank == 0) std::cerr << "GPU versions (-v 3, 4, 7) run as ONE process. Use mpiexec -n 1 (or no mpiexec).\n";
        MPI_Finalize();
        return EXIT_FAILURE;
    }
    const unsigned long startStep = args.getFilePath().empty() ? 0 : readCheckpointStep(args.getFilePath());

    if (rank != 0) {
        // Only rank 0 opens a window and draws. The other ranks only do math.
        ParticleSystem::headless = true;
        auto simulation = makeSimulation(args, worldDimensions, windowDim);
        if (!simulation) {
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }
        simulation->setStepCount(startStep);
        followRankZero(*simulation);
        simulation.reset();
        MPI_Finalize();
        return 0;
    }

    Window window(windowDim, "N-body simulation");
    RenderLoop renderLoop(window, true, true);
    renderLoop.setMaxSteps(args.getMaxSteps());

    std::shared_ptr<ParticleSimulation> particleSimulation = makeSimulation(args, worldDimensions, windowDim);
    if (!particleSimulation) {
        std::cerr << "Unhandled simulation version or initialization.\n";
        MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
    }
    particleSimulation->setStepCount(startStep);
    if (startStep > 0) std::cout << "Resuming from checkpoint at step " << startStep << std::endl;

    WindowInputManager windowInputManager(&window, &renderLoop, particleSimulation);
    renderLoop.runLoop(particleSimulation);

    // Ensure simulation/OpenGL objects release before MPI_Finalize
    particleSimulation.reset();
    freshStart();
    MPI_Finalize();
    return 0;
}
