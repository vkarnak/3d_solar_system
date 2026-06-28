#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <vector>
#include <string>
#include <iostream>
#include <cmath>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const unsigned int SCR_WIDTH = 1280;
const unsigned int SCR_HEIGHT = 800;

const char* vertexShaderSource = R"(#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTex;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

out vec2 TexCoord;
out vec3 FragPos;
out vec3 Normal;

void main()
{
    TexCoord = aTex;
    FragPos = vec3(model * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(model))) * aPos;

    gl_Position = projection * view * model * vec4(aPos, 1.0);
}
)";

const char* fragmentShaderSource = R"(#version 330 core
out vec4 FragColor;

in vec2 TexCoord;
in vec3 FragPos;
in vec3 Normal;

uniform sampler2D texture1;
uniform vec3 viewPos;

uniform vec3 lightPos;
uniform vec3 lightColor;

uniform vec3 lightPos2;
uniform vec3 lightColor2;

uniform bool isSun;

void main()
{
    vec3 color = texture(texture1, TexCoord).rgb;

    if (isSun)
    {
        FragColor = vec4(color, 1.0);
        return;
    }

    vec3 ambient = 0.1 * color;

    vec3 norm = normalize(Normal);
    vec3 viewDir = normalize(viewPos - FragPos);

    vec3 lightDir = normalize(lightPos - FragPos);
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = diff * lightColor * color;
    vec3 reflectDir = reflect(-lightDir, norm);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 32.0);
    vec3 specular = 0.4 * spec * lightColor;

    vec3 lightDir2 = normalize(lightPos2 - FragPos);
    float diff2 = max(dot(norm, lightDir2), 0.0);
    vec3 diffuse2 = diff2 * lightColor2 * color;
    vec3 reflectDir2 = reflect(-lightDir2, norm);
    float spec2 = pow(max(dot(viewDir, reflectDir2), 0.0), 16.0);
    vec3 specular2 = 0.2 * spec2 * lightColor2;

    FragColor = vec4(ambient + diffuse + specular + diffuse2 + specular2, 1.0);
}
)";

struct CelestialBody {
    std::string name;
    float radius;
    float distance;
    float rotationSpeed;
    float orbitSpeed;
    GLuint texture;
    std::vector<CelestialBody*> children;
};

struct Ring {
    GLuint texture;
    float innerRadius;
    float outerRadius;
};

float timeScale = 1.0f;
float deltaTime = 0.0f;
float lastFrame = 0.0f;

glm::vec3 cameraPos(0.0f, 10.0f, 30.0f);
glm::vec3 cameraFront(0.0f, -0.2f, -1.0f);
glm::vec3 cameraUp(0.0f, 1.0f, 0.0f);

float yaw = -90.0f, pitch = 0.0f;
bool firstMouse = true;
float lastX = SCR_WIDTH / 2.0f, lastY = SCR_HEIGHT / 2.0f;
bool leftMousePressed = false;

GLuint sphereVAO, ringVAO;
int sphereIndexCount, ringIndexCount;

CelestialBody* sun;
Ring saturnRing;
GLuint starsTex;

GLuint compileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    return shader;
}

GLuint createProgram() {
    GLuint vs = compileShader(GL_VERTEX_SHADER, vertexShaderSource);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fragmentShaderSource);
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    return program;
}

GLuint loadTexture(const char* path) {
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    int w, h, c;
    unsigned char* data = stbi_load(path, &w, &h, &c, 0);
    if (data) {
        GLenum format = (c == 3) ? GL_RGB : GL_RGBA;
        glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    stbi_image_free(data);
    return tex;
}

void createSphere(int sectors = 48, int stacks = 48) {
    std::vector<float> vertices;
    std::vector<unsigned int> indices;

    for (int i = 0; i <= stacks; ++i) {
        float v = (float)i / stacks;
        float phi = v * M_PI;

        for (int j = 0; j <= sectors; ++j) {
            float u = (float)j / sectors;
            float theta = u * 2 * M_PI;

            float x = sin(phi) * cos(theta);
            float y = cos(phi);
            float z = sin(phi) * sin(theta);

            vertices.push_back(x);
            vertices.push_back(y);
            vertices.push_back(z);
            vertices.push_back(u);
            vertices.push_back(v);
        }
    }

    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < sectors; ++j) {
            int first = i * (sectors + 1) + j;
            int second = first + sectors + 1;
            indices.push_back(first);
            indices.push_back(second);
            indices.push_back(first + 1);
            indices.push_back(second);
            indices.push_back(second + 1);
            indices.push_back(first + 1);
        }
    }

    sphereIndexCount = indices.size();

    GLuint VBO, EBO;
    glGenVertexArrays(1, &sphereVAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);

    glBindVertexArray(sphereVAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
}

void createRing(float innerRadius, float outerRadius, int segments = 64) {
    std::vector<float> vertices;
    std::vector<unsigned int> indices;

    for (int i = 0; i <= segments; ++i) {
        float angle = 2.0f * M_PI * i / segments;
        float xOuter = cos(angle) * outerRadius;
        float zOuter = sin(angle) * outerRadius;
        float xInner = cos(angle) * innerRadius;
        float zInner = sin(angle) * innerRadius;

        vertices.push_back(xOuter); vertices.push_back(0.0f); vertices.push_back(zOuter);
        vertices.push_back(1.0f); vertices.push_back(0.0f);
        vertices.push_back(xInner); vertices.push_back(0.0f); vertices.push_back(zInner);
        vertices.push_back(0.0f); vertices.push_back(0.0f);

        int idx = i * 2;
        indices.push_back(idx);
        indices.push_back(idx + 1);
        indices.push_back(idx + 2);
        indices.push_back(idx + 1);
        indices.push_back(idx + 3);
        indices.push_back(idx + 2);
    }
    ringIndexCount = indices.size();

    GLuint VBO, EBO;
    glGenVertexArrays(1, &ringVAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);

    glBindVertexArray(ringVAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
}

void drawBody(GLuint program, CelestialBody* body, glm::mat4 parent, float time)
{
    glm::mat4 model = parent;
    model = glm::rotate(model, time * body->orbitSpeed, glm::vec3(0, 1, 0));
    model = glm::translate(model, glm::vec3(body->distance, 0, 0));
    model = glm::rotate(model, time * body->rotationSpeed, glm::vec3(0, 1, 0));
    model = glm::scale(model, glm::vec3(body->radius));

    bool isSun = (body->name == "Sun");

    glUniformMatrix4fv(glGetUniformLocation(program, "model"),
        1, GL_FALSE, glm::value_ptr(model));
    glUniform1i(glGetUniformLocation(program, "isSun"), isSun);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, body->texture);
    glUniform1i(glGetUniformLocation(program, "texture1"), 0);

    glBindVertexArray(sphereVAO);
    glDrawElements(GL_TRIANGLES, sphereIndexCount, GL_UNSIGNED_INT, 0);

    if (body->name == "Saturn") {
        glBindVertexArray(ringVAO);
        glBindTexture(GL_TEXTURE_2D, saturnRing.texture);
        glDrawElements(GL_TRIANGLES, ringIndexCount, GL_UNSIGNED_INT, 0);
    }

    for (auto* child : body->children)
        drawBody(program, child, model, time);
}

void processInput(GLFWwindow* window) {
    float speed = 15.0f * deltaTime;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) cameraPos += speed * cameraFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) cameraPos -= speed * cameraFront;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * speed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * speed;
    if (glfwGetKey(window, GLFW_KEY_KP_ADD) == GLFW_PRESS) timeScale += 0.5f * deltaTime;
    if (glfwGetKey(window, GLFW_KEY_KP_SUBTRACT) == GLFW_PRESS) timeScale -= 0.5f * deltaTime;
}

void mouse_button_callback(GLFWwindow* window, int button, int action, int mods) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        leftMousePressed = (action == GLFW_PRESS);
        if (leftMousePressed) firstMouse = true;
    }
}

void mouse_callback(GLFWwindow* window, double xpos, double ypos) {
    if (!leftMousePressed) return;

    if (firstMouse) { lastX = xpos; lastY = ypos; firstMouse = false; }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;
    lastX = xpos; lastY = ypos;

    float sensitivity = 0.1f;
    xoffset *= sensitivity;
    yoffset *= sensitivity;

    yaw += xoffset;
    pitch += yoffset;
    pitch = glm::clamp(pitch, -89.0f, 89.0f);

    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

int main() {
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Solar System", nullptr, nullptr);
    glfwMakeContextCurrent(window);
    gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);

    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

    glEnable(GL_DEPTH_TEST);

    GLuint program = createProgram();
    createSphere();
    createRing(1.2f, 2.5f); 

    starsTex = loadTexture("textures/stars.jpg");
    GLuint sunTex = loadTexture("textures/sun.jpg");
    GLuint earthTex = loadTexture("textures/earth.jpg");
    GLuint moonTex = loadTexture("textures/moon.jpg");
    GLuint venusTex = loadTexture("textures/venus.jpg");
    saturnRing.texture = loadTexture("textures/saturn_ring.png"); 

    sun = new CelestialBody{ "Sun", 2.5f, 0, 0.2f, 0, sunTex };

    auto mercury = new CelestialBody{ "Mercury", 0.3f, 4.0f, 1.0f, 1.2f, loadTexture("textures/mercury.jpg") };
    auto venus = new CelestialBody{ "Venus",   0.5f, 6.0f, 0.02f, 0.9f, venusTex }; 
    auto earth = new CelestialBody{ "Earth",   0.6f, 8.0f, 1.0f, 0.7f, earthTex };
    auto mars = new CelestialBody{ "Mars",    0.4f, 10.0f, 1.1f, 0.6f, loadTexture("textures/mars.jpg") };
    auto jupiter = new CelestialBody{ "Jupiter", 1.2f, 14.0f, 1.5f, 0.4f, loadTexture("textures/jupiter.jpg") };
    auto saturn = new CelestialBody{ "Saturn",  1.0f,18.0f, 1.3f, 0.3f, loadTexture("textures/saturn.jpg") };
    auto uranus = new CelestialBody{ "Uranus",  0.8f,22.0f, 1.1f, 0.2f, loadTexture("textures/uranus.jpg") };
    auto neptune = new CelestialBody{ "Neptune", 0.8f,26.0f, 1.0f, 0.15f, loadTexture("textures/neptune.jpg") };

    earth->children.push_back(new CelestialBody{ "Moon", 0.2f, 1.2f, 1.5f, 2.0f, moonTex });

    mars->children.push_back(new CelestialBody{ "Phobos", 0.1f, 0.8f, 1.2f, 2.5f, loadTexture("textures/moon.jpg") });
    mars->children.push_back(new CelestialBody{ "Deimos", 0.08f, 1.2f, 1.1f, 2.0f, loadTexture("textures/moon.jpg") });

    jupiter->children.push_back(new CelestialBody{ "Io",       0.15f, 1.5f, 1.3f, 2.2f, loadTexture("textures/moon.jpg") });
    jupiter->children.push_back(new CelestialBody{ "Europa",   0.14f, 2.0f, 1.2f, 2.0f, loadTexture("textures/moon.jpg") });
    jupiter->children.push_back(new CelestialBody{ "Ganymede", 0.18f, 2.6f, 1.1f, 1.8f, loadTexture("textures/moon.jpg") });
    jupiter->children.push_back(new CelestialBody{ "Callisto", 0.17f, 3.2f, 1.0f, 1.6f, loadTexture("textures/moon.jpg") });

    saturn->children.push_back(new CelestialBody{ "Titan",     0.2f, 8.0f, 1.2f, 2.0f, loadTexture("textures/moon.jpg") });
    saturn->children.push_back(new CelestialBody{ "Enceladus", 0.12f, 5.0f, 1.3f, 2.4f, loadTexture("textures/moon.jpg") });
    saturn->children.push_back(new CelestialBody{ "Rhea",      0.1f, 6.0f, 1.1f, 2.1f, loadTexture("textures/moon.jpg") });
    saturn->children.push_back(new CelestialBody{ "Dione",     0.09f, 4.5f, 1.1f, 2.0f, loadTexture("textures/moon.jpg") });

    sun->children = { mercury, venus, earth, mars, jupiter, saturn, uranus, neptune };

    while (!glfwWindowShouldClose(window)) {
        float current = glfwGetTime();
        deltaTime = current - lastFrame;
        lastFrame = current;

        processInput(window);

        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glUseProgram(program);

        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
        glm::mat4 projection = glm::perspective(glm::radians(45.0f),
            (float)SCR_WIDTH / SCR_HEIGHT, 0.1f, 100.0f);

        glUniformMatrix4fv(glGetUniformLocation(program, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(program, "projection"), 1, GL_FALSE, glm::value_ptr(projection));

        glUniform3f(glGetUniformLocation(program, "lightPos"), 0.0f, 0.0f, 0.0f);
        glUniform3f(glGetUniformLocation(program, "lightColor"), 1.0f, 1.0f, 0.9f); 

        glUniform3f(glGetUniformLocation(program, "lightPos2"), -15.0f, 10.0f, 10.0f);
        glUniform3f(glGetUniformLocation(program, "lightColor2"), 0.5f, 0.5f, 1.0f);

        glDepthMask(GL_FALSE);
        glm::mat4 bg = glm::translate(glm::mat4(1.0f), cameraPos);
        bg = glm::scale(bg, glm::vec3(80.0f));
        glUniformMatrix4fv(glGetUniformLocation(program, "model"), 1, GL_FALSE, glm::value_ptr(bg));
        glUniform1i(glGetUniformLocation(program, "isSun"), false);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, starsTex);
        glUniform1i(glGetUniformLocation(program, "texture1"), 0);
        glBindVertexArray(sphereVAO);
        glDrawElements(GL_TRIANGLES, sphereIndexCount, GL_UNSIGNED_INT, 0);
        glDepthMask(GL_TRUE);

        drawBody(program, sun, glm::mat4(1.0f), current * timeScale);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;
}