#include "Camera.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

Camera::Camera(const glm::vec3& position, float yawDeg, float pitchDeg)
    : pos_(position), yaw_(yawDeg), pitch_(pitchDeg) {
    updateVectors();
}

void Camera::move(float forward, float right, float up, float dt, bool fast) {
    float v = speed * (fast ? fastMultiplier : 1.0f) * dt;
    pos_ += front_ * (forward * v);
    pos_ += right_ * (right * v);
    pos_ += glm::vec3(0, 1, 0) * (up * v);
}

void Camera::rotate(float dx, float dy) {
    yaw_ += dx * sensitivity;
    pitch_ -= dy * sensitivity;  // no ecra o y cresce para baixo
    // Limitar o pitch: a 90 graus front fica paralelo ao "up" e o lookAt degenera.
    pitch_ = std::clamp(pitch_, -89.0f, 89.0f);
    updateVectors();
}

// Inverso de updateVectors(): direcao -> angulos. pitch = asin(d.y), yaw = atan2(d.z, d.x).
void Camera::lookAt(const glm::vec3& target) {
    glm::vec3 d = target - pos_;
    if (glm::length(d) < 1e-6f) return;
    d = glm::normalize(d);
    pitch_ = std::clamp(glm::degrees(std::asin(d.y)), -89.0f, 89.0f);
    yaw_ = glm::degrees(std::atan2(d.z, d.x));
    updateVectors();
}

// Coordenadas esfericas -> vetor direcao. yaw = -90 olha para -Z (convencao OpenGL).
void Camera::updateVectors() {
    float y = glm::radians(yaw_), p = glm::radians(pitch_);
    front_ = glm::normalize(glm::vec3(std::cos(y) * std::cos(p), std::sin(p), std::sin(y) * std::cos(p)));
    right_ = glm::normalize(glm::cross(front_, glm::vec3(0, 1, 0)));
}

glm::mat4 Camera::view() const { return glm::lookAt(pos_, pos_ + front_, glm::vec3(0, 1, 0)); }

glm::mat4 Camera::projection(float aspect) const {
    return glm::perspective(glm::radians(fovDeg), aspect, nearPlane, farPlane);
}
