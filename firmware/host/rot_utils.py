#!/usr/bin/env python3
"""Shared rotation/augmentation utilities for the v4.4 firmware fix round.

Used by host/eval_rotated.py (model selection) and
host/prep_host_data_rotated.py (C host-test data), so both use the
IDENTICAL mounts, canonical constants and de-rotation. The C code
(features.c) implements the same de-rotation in fixed point; the
Python version here is the float reference it is checked against.

Mount model (Grok's 1,000-cow test, RESULTS_v4.4_1000cow_test_by_Grok.md):
  roll ~ N(0, 20 deg), pitch ~ N(0, 10 deg), yaw ~ N(0, 10 deg),
  gain log-normal sigma 0.15 (~ +/-15%), zero-g bias N(0, 20 mg)/axis.

De-rotation (the collar's algorithm, float reference):
  g24_est = mean of the whole decimated stream (the collar's 24 h
  running mean, steady state). R_est = minimal rotation taking
  g24_est onto G24_CANON (the pooled mean gravity of the 6 training
  cows, in g). Apply R_est to the stream. tilt_deg is then the angle
  between the de-rotated window gravity and G24_CANON — which equals
  the angle between the raw window gravity and g24_est (rotations
  preserve angles), so tilt is mount-invariant by construction.
  gnorm_* come from the de-rotated window gravity.
"""
import os
import numpy as np

BASE = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
V41 = os.path.join(BASE, "v4.1-sim")
V43 = os.path.join(BASE, "v4.3-sim")

# Fixed seeds so the eval and the C host data use identical mounts.
SEED_MOUNTS = 20261201
SEED_AUGMENT = 20261202
N_TEST_MOUNTS = 20      # virtual cows per real cow in the herd eval
N_AUGMENT = 8           # augmented copies per training cow
ROLL_SD_DEG = 20.0
PITCH_SD_DEG = 10.0
YAW_SD_DEG = 10.0
GAIN_LOG_SD = 0.15
BIAS_SD_MG = 20.0


def rot_x(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def rot_y(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def rot_z(a):
    c, s = np.cos(a), np.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def mount_rotation(roll_deg, pitch_deg, yaw_deg):
    """R = Rz(yaw) @ Ry(pitch) @ Rx(roll), applied to accel vectors."""
    return (rot_z(np.deg2rad(yaw_deg))
            @ rot_y(np.deg2rad(pitch_deg))
            @ rot_x(np.deg2rad(roll_deg)))


def sample_mount(rng):
    """One random mount: (R, gain, bias_g)."""
    roll = rng.normal(0.0, ROLL_SD_DEG)
    pitch = rng.normal(0.0, PITCH_SD_DEG)
    yaw = rng.normal(0.0, YAW_SD_DEG)
    gain = float(np.exp(rng.normal(0.0, GAIN_LOG_SD)))
    bias = rng.normal(0.0, BIAS_SD_MG / 1000.0, size=3)  # g
    return mount_rotation(roll, pitch, yaw), gain, bias


def apply_mount(a, R, gain, bias):
    """Rotate + gain + bias a (N,3) accel array (g units)."""
    return (a @ R.T) * gain + bias


def minimal_rotation(from_vec, to_vec):
    """Minimal rotation taking unit-ish from_vec onto to_vec (Rodrigues).

    Returns a 3x3 matrix. If the vectors are (near-)parallel, identity;
    if antiparallel, any 180-degree rotation about a perpendicular axis
    (picks X unless the vector is along X)."""
    f = np.asarray(from_vec, dtype=float)
    t = np.asarray(to_vec, dtype=float)
    f = f / max(np.linalg.norm(f), 1e-12)
    t = t / max(np.linalg.norm(t), 1e-12)
    axis = np.cross(f, t)
    s = np.linalg.norm(axis)
    c = float(np.dot(f, t))
    if s < 1e-9:
        if c > 0:
            return np.eye(3)
        # antiparallel: rotate 180 deg about any perpendicular axis
        perp = np.array([1.0, 0.0, 0.0]) if abs(f[0]) < 0.9 \
            else np.array([0.0, 1.0, 0.0])
        axis = np.cross(f, perp)
        axis = axis / np.linalg.norm(axis)
        return 2.0 * np.outer(axis, axis) - np.eye(3)
    axis = axis / s
    k = np.array([[0.0, -axis[2], axis[1]],
                  [axis[2], 0.0, -axis[0]],
                  [-axis[1], axis[0], 0.0]])
    # Rodrigues: R = I + sin(theta) K + (1 - cos(theta)) K^2,
    # sin(theta) = |axis| (unnormalised cross norm), cos(theta) = c.
    return np.eye(3) + s * k + (1.0 - c) * (k @ k)


def angle_deg(a, b):
    """Angle (deg) between two vectors."""
    na = np.linalg.norm(a)
    nb = np.linalg.norm(b)
    if na < 1e-12 or nb < 1e-12:
        return 0.0
    c = float(np.dot(a, b) / (na * nb))
    return float(np.degrees(np.arccos(max(-1.0, min(1.0, c)))))
