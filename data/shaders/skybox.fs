#version 330 core
in vec3 v_dir;
uniform samplerCube u_texture;
uniform bool u_rotate_skybox_faces;
out vec4 FragColor;

vec3 rotateSpaceArenaFace(vec3 dir) {
    vec3 abs_dir = abs(dir);

    if (abs_dir.x >= abs_dir.y && abs_dir.x >= abs_dir.z) {
        vec2 face_uv = dir.x > 0.0
            ? vec2(-dir.z, -dir.y) / abs_dir.x
            : vec2(dir.z, -dir.y) / abs_dir.x;
        face_uv = -face_uv;

        return dir.x > 0.0
            ? vec3(1.0, -face_uv.y, -face_uv.x)
            : vec3(-1.0, -face_uv.y, face_uv.x);
    }

    if (abs_dir.y >= abs_dir.z) {
        if (dir.y > 0.0) {
            vec2 face_uv = vec2(dir.x, dir.z) / abs_dir.y;
            face_uv = vec2(face_uv.y, -face_uv.x);
            return vec3(face_uv.x, 1.0, face_uv.y);
        }

        vec2 face_uv = vec2(dir.x, -dir.z) / abs_dir.y;
        face_uv = vec2(-face_uv.y, face_uv.x);
        return vec3(face_uv.x, -1.0, -face_uv.y);
    }

    vec2 face_uv = dir.z > 0.0
        ? vec2(dir.x, -dir.y) / abs_dir.z
        : vec2(-dir.x, -dir.y) / abs_dir.z;
    face_uv = -face_uv;

    return dir.z > 0.0
        ? vec3(face_uv.x, -face_uv.y, 1.0)
        : vec3(-face_uv.x, -face_uv.y, -1.0);
}

void main() {
    vec3 dir = v_dir;

    if (u_rotate_skybox_faces) {
        dir = rotateSpaceArenaFace(dir);
    } else {
        if (abs(dir.y) >= max(abs(dir.x), abs(dir.z))) {
            dir.z = -dir.z;
        } else {
            dir.y = -dir.y;
        }
    }

    FragColor = textureLod(u_texture, dir, 0.0);
}