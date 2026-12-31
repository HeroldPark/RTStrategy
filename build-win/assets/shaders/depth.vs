#version 330

// 섀도 맵(깊이) 패스 전용. 깊이만 남기면 되므로 위치 외에는 아무것도 넘기지 않는다.
// mvp 하나만 쓰므로 DrawModel 경로와 rlgl 즉시 모드 배치 양쪽에서 그대로 동작한다.

in vec3 vertexPosition;

uniform mat4 mvp;

void main()
{
    gl_Position = mvp*vec4(vertexPosition, 1.0);
}
