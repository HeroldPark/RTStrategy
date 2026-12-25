#version 330

// 섀도 맵에는 색 첨부물이 없다. 출력은 버려지지만 GL이 프래그먼트 셰이더를 요구하므로 둔다.

out vec4 finalColor;

void main()
{
    finalColor = vec4(1.0);
}
