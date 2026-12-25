#version 330

// 월드 지오메트리용 프래그먼트 셰이더.
//
// 이 셰이더는 조명을 "다시" 계산하지 않는다. 확산광(N·L)은 예전처럼 메시를 구울 때
// 정점 색에 들어가 있고, 여기서는 정점 색만으로는 만들 수 없는 두 가지를 덧붙인다:
//   1) 그림자  - 섀도 맵으로 "해가 이 점을 보는가"를 판정해 그늘이면 어둡게
//   2) 거리 안개 - 먼 지형을 하늘색으로 날려 깊이감을 만든다
// 둘 다 곱하거나 섞기만 하므로 기존 지형/유닛 색 대비가 그대로 유지된다.

in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragPosition;
in vec3 fragNormal;

uniform sampler2D texture0;  // raylib이 재질의 디퓨즈 맵을 여기에 넣는다
uniform vec4      colDiffuse;

// --- 그림자 ---
uniform sampler2D shadowMap;
uniform mat4      lightViewProj; // 월드 -> 빛 클립 공간
uniform vec3      lightDir;      // 지면에서 해를 향하는 방향 (정규화됨)
uniform vec3      shadowTint;    // 그늘에서 색에 곱할 값 (1보다 작고 살짝 푸르게)
uniform float     shadowTexel;   // 1 / 섀도 맵 한 변
uniform float     shadowOn;      // 0이면 그림자 끔 (셰이더는 떴지만 맵이 없을 때)

// --- 안개 ---
uniform vec3  viewPos;
uniform vec3  fogColor;
uniform float fogStart;
uniform float fogEnd;
uniform float fogMax; // 안개가 먹을 수 있는 최대 비율 (1이면 완전히 가려짐)

out vec4 finalColor;

// 3x3 PCF. 돌려주는 값은 "빛을 받는 정도" 0~1.
float SunVisibility(float ndl)
{
    vec4 lightClip = lightViewProj*vec4(fragPosition, 1.0);
    vec3 proj      = lightClip.xyz/lightClip.w;
    proj           = proj*0.5 + 0.5;

    // 섀도 맵이 덮지 않는 바깥(카메라에서 먼 곳)은 그냥 빛을 받는 것으로 둔다
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) return 1.0;

    // 경사에 비례한 바이어스
    float bias = max(0.0022*(1.0 - ndl), 0.0007);

    float lit = 0.0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            float depth = texture(shadowMap, proj.xy + vec2(float(x), float(y))*shadowTexel).r;
            lit += (proj.z - bias > depth) ? 0.0 : 1.0;
        }
    }
    return lit/9.0;
}

void main()
{
    vec4 color = texture(texture0, fragTexCoord)*colDiffuse*fragColor;

    if (shadowOn > 0.5)
    {
        // 해를 얼마나 마주보는가. 즉시 모드 지오메트리는 법선이 없을 수 있으므로 길이로 확인하고,
        // 그런 면은 그림자를 온전히 받는 것으로 둔다(건물처럼 대부분 해를 향하는 면들이다).
        float ndl = 1.0;
        if (dot(fragNormal, fragNormal) > 1e-4) ndl = max(dot(normalize(fragNormal), lightDir), 0.0);

        // 이미 해를 등진 면은 정점 색(구워 둔 N·L)에서 어두워져 있다. 거기에 그림자까지 곱하면
        // 같은 이유로 두 번 어두워져 새까매지므로, 해를 마주보는 정도만큼만 그림자를 적용한다.
        float facing = smoothstep(0.0, 0.35, ndl);
        float shade  = mix(1.0, SunVisibility(ndl), facing);
        color.rgb *= mix(shadowTint, vec3(1.0), shade);
    }

    float fog = clamp((length(fragPosition - viewPos) - fogStart)/max(fogEnd - fogStart, 1.0), 0.0, 1.0);
    fog       = fog*fog*(3.0 - 2.0*fog)*fogMax; // 스무스스텝: 안개가 시작되는 경계가 눈에 띄지 않게
    color.rgb = mix(color.rgb, fogColor, fog);

    finalColor = color;
}
