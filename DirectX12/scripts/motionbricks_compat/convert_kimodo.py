"""Local rotation to MSKN xyzw for verify_player.retarget."""
from scipy.spatial.transform import Rotation


def quaternion(matrix):
    return Rotation.from_matrix(matrix).as_quat()
