#version 330

// 월드 지오메트리용 정점 셰이더.
// 정점 색에는 이미 재질색 x 경사 음영 x AO가 구워져 있으므로 여기서 조명을 다시 계산하지 않는다.
// 프래그먼트 셰이더가 쓸 월드 좌표와 법선만 넘긴다 (그림자 조회 + 안개 거리).

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;

out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragPosition;
out vec3 fragNormal;

void main()
{
    fragTexCoord = vertexTexCoord;
    fragColor    = vertexColor;
    fragPosition = vec3(matModel*vec4(vertexPosition, 1.0));
    fragNormal   = vec3(matNormal*vec4(vertexNormal, 0.0));

    gl_Position = mvp*vec4(vertexPosition, 1.0);
}
