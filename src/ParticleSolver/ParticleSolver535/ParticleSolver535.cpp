#include "ParticleSolver535.h"
#include <mpi.h>
#include <omp.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <glm/gtx/norm.hpp>

namespace {
void computeRankRange(size_t total, int rank, int world_size, size_t &start_idx, size_t &end_idx) {
    size_t base = total / static_cast<size_t>(world_size);
    size_t rem  = total % static_cast<size_t>(world_size);
    size_t r    = static_cast<size_t>(rank);

    start_idx = r * base + std::min(r, rem);
    size_t count = base + (r < rem ? 1 : 0);
    end_idx = start_idx + count;
}
} // namespace

ParticleSolver535::ParticleSolver535(float stepSize, float squaredSoft) : ParticleSolver() {
    this->squaredSoftening = squaredSoft;
    this->timeStep = stepSize;
    this->G = 1.0f;
}

void ParticleSolver535::updateParticlePositions(ParticleSystem *particles) {
    if (!particles) return;

    int rank = 0;
    int world_size = 1;
    int initialized = 0;
    MPI_Initialized(&initialized);
    if (initialized) {
        MPI_Comm_rank(MPI_COMM_WORLD, &rank);
        MPI_Comm_size(MPI_COMM_WORLD, &world_size);
    }

    const size_t n = particles->size();
    size_t start_idx = 0;
    size_t end_idx = n;

    if (world_size > 1) {
        computeRankRange(n, rank, world_size, start_idx, end_idx);
    }

    #pragma omp parallel for schedule(static) shared(particles, start_idx, end_idx)
    for (size_t i = start_idx; i < end_idx; i++) {
        this->computeGravityForce(particles, static_cast<unsigned int>(i));
    }

    #pragma omp parallel for schedule(static) shared(particles, start_idx, end_idx)
    for (size_t i = start_idx; i < end_idx; i++) {
        particles->updateParticlePosition(static_cast<unsigned int>(i), this->timeStep);
    }

    if (world_size > 1 && n > 0) {
        std::vector<int> recv_counts(world_size, 0);
        std::vector<int> displs(world_size, 0);
        int offset = 0;

        for (int r = 0; r < world_size; r++) {
            size_t r_start = 0, r_end = 0;
            computeRankRange(n, r, world_size, r_start, r_end);
            recv_counts[r] = static_cast<int>((r_end - r_start) * 4);
            displs[r] = offset;
            offset += recv_counts[r];
        }

        const size_t local_count = end_idx - start_idx;
        std::vector<float> local_buf(local_count * 4);
        for (size_t k = 0; k < local_count; k++) {
            const glm::vec4 &p = particles->getPositions()[start_idx + k];
            local_buf[k * 4 + 0] = p.x;
            local_buf[k * 4 + 1] = p.y;
            local_buf[k * 4 + 2] = p.z;
            local_buf[k * 4 + 3] = p.w;
        }

        // If getPositions() returns a std::vector<glm::vec4>&, use particles->getPositions().data()
        float *pos_data = reinterpret_cast<float *>(particles->getPositions());

        MPI_Allgatherv(
            local_buf.data(),
            static_cast<int>(local_buf.size()),
            MPI_FLOAT,
            pos_data,
            recv_counts.data(),
            displs.data(),
            MPI_FLOAT,
            MPI_COMM_WORLD
        );
    }
}

void ParticleSolver535::computeGravityForce(ParticleSystem *particles, const unsigned int particleId) {
    glm::vec4 particlePosition = particles->getPositions()[particleId];
    glm::vec4 totalForce(0.f);

    for (size_t j = 0; j < particles->size(); j++) {
        if (particleId != j) {
            const glm::vec4 vector_i_j = particles->getPositions()[j] - particlePosition;
            const float distance_i_j = std::pow(glm::length2(vector_i_j) + this->squaredSoftening, 1.5f);
            totalForce += ((G * particles->getMasses()[j].x) / distance_i_j) * vector_i_j;
        }
    }

    particles->getForces()[particleId] = totalForce;
}

bool ParticleSolver535::usesGPU() {
    return false;
}

float ParticleSolver535::getSquaredSoftening() {
    return this->squaredSoftening;
}