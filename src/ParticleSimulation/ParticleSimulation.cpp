#include "ParticleSimulation.h"
#include <mpi.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

// Same split as ParticleSolver535: the first (n % size) ranks get one extra particle.
// Counts are in floats (each particle is one glm::vec4 = 4 floats).
void sliceLayout(size_t n, int size, std::vector<int> &counts, std::vector<int> &displs) {
    counts.assign(size, 0);
    displs.assign(size, 0);
    int offset = 0;
    for (int r = 0; r < size; r++) {
        size_t base = n / static_cast<size_t>(size);
        size_t rem = n % static_cast<size_t>(size);
        size_t count = base + (static_cast<size_t>(r) < rem ? 1 : 0);
        counts[r] = static_cast<int>(count * 4);
        displs[r] = offset;
        offset += counts[r];
    }
}

// Velocities and accelerations are only correct on the rank that owns each slice.
// This copies every rank's slice into rank 0's array.
void gatherSlicesToRankZero(glm::vec4 *data, size_t n, int rank, int size) {
    std::vector<int> counts, displs;
    sliceLayout(n, size, counts, displs);
    float *buf = reinterpret_cast<float *>(data);
    if (rank == 0) {
        MPI_Gatherv(MPI_IN_PLACE, 0, MPI_FLOAT, buf, counts.data(), displs.data(), MPI_FLOAT, 0, MPI_COMM_WORLD);
    } else {
        MPI_Gatherv(buf + displs[rank], counts[rank], MPI_FLOAT, nullptr, nullptr, nullptr, MPI_FLOAT, 0, MPI_COMM_WORLD);
    }
}

} // namespace

ParticleSimulation::ParticleSimulation(
    std::unique_ptr<ParticleSystemInitializer> particleSystemInitializer,
    std::unique_ptr<ParticleSolver> particleSysSolver,
    glm::vec3 worldDim,
    glm::vec2 windowDim
)
{
    this->particleSolver = std::move(particleSysSolver);
    this->particleSystem = particleSystemInitializer->generateParticles(worldDim, particleSolver->usesGPU());
    // Headless runs and MPI worker ranks have no OpenGL context, so they never draw.
    if (!ParticleSystem::headless) {
        this->particleDrawer = std::make_unique<ParticleDrawer>(worldDim, windowDim);
    }
    if (!this->particleSolver->usesGPU()) {
        this->syncInitialState();
    }
}

ParticleSimulation::~ParticleSimulation() = default;

void ParticleSimulation::draw(const float dt) {
    if (!this->particleSystem || !this->particleDrawer) return;
    this->particleDrawer->draw(this->particleSystem->size(), dt);
    if (particleSolver && particleSolver->usesGPU()) return;
    this->lockParticlesBuffer();
}

void ParticleSimulation::update() {
    if (!this->particleSolver || !this->particleSystem) return;
    this->particleSolver->updateParticlePositions(this->particleSystem.get());
    this->stepCount++;
    if (particleSolver->usesGPU()) return;
    if (this->checkpointEvery > 0 && this->stepCount % this->checkpointEvery == 0) {
        this->saveCheckpoint();
    }
    if (!ParticleSystem::headless) {
        this->waitParticlesBuffer();
    }
}

// The galaxy start is random (seeded from the clock), so every MPI rank used to build a
// DIFFERENT galaxy. Here rank 0 sends its starting state to everyone, so all ranks agree.
void ParticleSimulation::syncInitialState() {
    int initialized = 0;
    MPI_Initialized(&initialized);
    if (!initialized) return;
    int size = 1;
    MPI_Comm_size(MPI_COMM_WORLD, &size);
    if (size == 1) return;

    const int count = static_cast<int>(this->particleSystem->size() * 4);
    MPI_Bcast(this->particleSystem->getPositions(), count, MPI_FLOAT, 0, MPI_COMM_WORLD);
    MPI_Bcast(this->particleSystem->getVelocities(), count, MPI_FLOAT, 0, MPI_COMM_WORLD);
    MPI_Bcast(this->particleSystem->getAccelerations(), count, MPI_FLOAT, 0, MPI_COMM_WORLD);
    MPI_Bcast(this->particleSystem->getMasses(), count, MPI_FLOAT, 0, MPI_COMM_WORLD);
}

void ParticleSimulation::saveCheckpoint() {
    const double startTime = MPI_Wtime();
    int rank = 0, size = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);
    const size_t n = this->particleSystem->size();

    // Positions are already complete on every rank (Allgatherv every step).
    // Velocities and accelerations are not, so rank 0 collects them first.
    if (size > 1) {
        gatherSlicesToRankZero(this->particleSystem->getVelocities(), n, rank, size);
        gatherSlicesToRankZero(this->particleSystem->getAccelerations(), n, rank, size);
    }

    if (rank == 0) {
        const char *dirEnv = std::getenv("CHECKPOINT_DIR");
        const std::string dir = dirEnv ? std::string(dirEnv) + "/" : "";
        const std::string tmpPath = dir + "checkpoint.tmp";
        const std::string finalPath = dir + "checkpoint.txt";

        bool ok = false;
        {
            // Write to a temp file first, then rename, so a crash mid-write
            // never leaves a half-written checkpoint.txt behind.
            std::ofstream out(tmpPath);
            if (out) {
                // 9 digits = exact float round trip, so a resumed run continues bit-for-bit.
                out << std::setprecision(9) << *this->particleSystem;
                out << "Step: " << this->stepCount << "\n";
                out.close();
                ok = out.good();
            }
        }
        if (ok) {
            std::remove(finalPath.c_str());   // Windows rename() fails if the target exists
            ok = (std::rename(tmpPath.c_str(), finalPath.c_str()) == 0);
        }
        if (ok) {
            std::cout << "Checkpoint saved at step " << this->stepCount << std::endl;
        } else {
            std::cerr << "Checkpoint FAILED at step " << this->stepCount << ": cannot write " << finalPath
                      << " (does the folder exist, and can this user write to it?)" << std::endl;
        }
    }
    this->checkpointSeconds += MPI_Wtime() - startTime;
}

void ParticleSimulation::lockParticlesBuffer()
{
    if (this->gSync)
    {
        glDeleteSync(this->gSync);
    }
    this->gSync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

void ParticleSimulation::waitParticlesBuffer()
{
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    if (gSync) {
        GLenum waitReturn;
        do {
            waitReturn = glClientWaitSync(gSync, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000);
        } while (waitReturn == GL_TIMEOUT_EXPIRED);
    }
}
