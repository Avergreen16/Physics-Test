#include <include/core.hpp>
#include <include/render.hpp>
#include <include/wrapper.hpp>
#include <include/ui.hpp>
#include <include/physics3d.hpp>

#include "physics-objects.hpp"
#include "terraingen.hpp"
#include "wrapper/opengl/wrapper.hpp"

//#include "ui.cpp"

bool debug_mode = false;

struct star {
    vec3 dir;
    vec3 color;
    float luminosity;
};

void render_billboards(uint camera, std::vector<vec3> origins, std::vector<vec4> textures, std::vector<vec4> colors, std::vector<vec2> sizes, ivec2 framebuffer_size, axiom::texture& texture) {
    static axiom::vertices vertices;
    if (!vertices.initialized)
        vertices.init();

    axiom::transform3d camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera);
    axiom::camera3d& camera_cam = axiom::ecs.get_component<axiom::camera3d>(camera);
    mat4 view = axiom::get_view(camera_cam, camera_transform);
    mat4 proj = axiom::get_proj(camera_cam);

    std::vector<axiom::texture_vertex3d> tvs;

    axiom::transform3d transform;
    transform.position = vec3(0.0f);
    transform.orientation = glm::identity<mat3>();

    mat4 model = axiom::get_model(transform, camera_transform);

    mat4 inv_model = glm::inverse(model);
    mat4 inv_view = glm::inverse(view);
    mat4 inv_proj = glm::inverse(proj);

    uint i = 0;
    for(vec3 vvv : origins) {
        vec4 pos = view * model * vec4(vvv, 1.0f);

        pos = proj * pos;
        pos /= pos.w;
        
        vec2 pp = pos.xy() * vec2(framebuffer_size) * 0.5f;
        pp = round(pp);
        pp /= vec2(framebuffer_size) * 0.5f;
        
        vec4 pcenter = vec4(pp, pos.z, 1.0);
        pcenter = inv_proj * pcenter;
        pcenter /= pcenter.w;

        //

        vec2 size = sizes[i] / vec2(framebuffer_size);

        vec4 p = vec4(size, pos.z, 1.0f);
        p = inv_proj * p;
        p /= p.w;

        size = glm::abs(p.xy());

        pcenter = inv_model * inv_view * pcenter;

        vvv = pcenter.xyz();

        //

        vec4 tex_range = textures[i];
        vec4 color = colors[i];

        //
        std::vector<axiom::texture_vertex3d> vs;
        vs.push_back(axiom::texture_vertex3d(vec3(-1.0f, -1.0f, 0.0f), vec2(0.0f, 0.0f), color, vec3(0.0f)));
        vs.push_back(axiom::texture_vertex3d(vec3(1.0f, -1.0f, 0.0f), vec2(1.0f, 0.0f), color, vec3(0.0f)));
        vs.push_back(axiom::texture_vertex3d(vec3(-1.0f, 1.0f, 0.0f), vec2(0.0f, 1.0f), color, vec3(0.0f)));
        vs.push_back(axiom::texture_vertex3d(vec3(1.0f, 1.0f, 0.0f), vec2(1.0f, 1.0f), color, vec3(0.0f)));

        vs = {vs[0], vs[1], vs[3], vs[0], vs[3], vs[2]};

        for(auto& v : vs) {
            v.position = vvv + transpose(mat3(view)) * (v.position * vec3(size, 1.0f) + vec3(vec2(int(sizes[i].x) % 2, int(sizes[i].x) % 2) / vec2(framebuffer_size), 0.0f));

            v.texture = v.texture * tex_range.zw() + tex_range.xy();
        }

        tvs.insert(tvs.end(), vs.begin(), vs.end());
        //}
        ++i;
    }

    transform.orientation = glm::identity<mat3>();
    model = axiom::get_model(transform, camera_transform);

    vertices.vertex_buffer_data(tvs.data(), tvs.size(), sizeof(axiom::texture_vertex3d), axiom::usage_type::STREAM_DRAW);
    vertices.add_vertex_attribute(0, 3, axiom::var_type::FLOAT, false, sizeof(axiom::texture_vertex3d), 0);
    vertices.add_vertex_attribute(1, 2, axiom::var_type::FLOAT, false, sizeof(axiom::texture_vertex3d), sizeof(float) * 3);
    vertices.add_vertex_attribute(2, 4, axiom::var_type::FLOAT, false, sizeof(axiom::texture_vertex3d), sizeof(float) * 5);
    vertices.add_vertex_attribute(3, 3, axiom::var_type::FLOAT, false, sizeof(axiom::texture_vertex3d), sizeof(float) * 9);

    axiom::shader& texture_shader = axiom::get_shader("texture3d");
    vec3 light_dir = vec3(0.0f, 0.0f, 0.0f);

    texture_shader.use();
    texture.bind(0);
    vertices.bind();

    axiom::push_uniform(0, &model);
    axiom::push_uniform(1, &view);
    axiom::push_uniform(2, &proj);

    vertices.draw_vertices_triangles();
}

std::vector<std::string> split(const std::string& str, char delim) {
    std::vector<std::string> tokens;
    std::stringstream ss(str);
    std::string token;

    while (std::getline(ss, token, delim)) {
        tokens.push_back(token);
    }

    return tokens;
}

vec3 color_from_bv(float bv) {
    static const vec3 colors[] = {
        {0.55f, 0.65f, 1.00f}, // Blue
        {0.75f, 0.82f, 1.00f}, // Blue-white
        {1.00f, 1.00f, 1.00f}, // White
        {1.00f, 0.93f, 0.78f}, // Yellow-white
        {1.00f, 0.78f, 0.48f}, // Orange
        {1.00f, 0.48f, 0.30f}  // Red
    };

    static const float bv_values[] = {
        -0.3f, 0.0f, 0.3f, 0.6f, 1.2f, 1.8f
    };

    bv = glm::clamp(bv, -0.3f, 1.8f);

    int i = 0;
    while(i < 5) {
        float prev_value = bv_values[i];
        float next_value = bv_values[i + 1];

        if(bv <= next_value) {
            float v = (bv - prev_value) / (next_value - prev_value);

            return glm::mix(colors[i], colors[i + 1], v);
        }
    }

    return colors[5];
}

std::vector<star> create_stars(uint num_stars) {
    /*
    axiom::text_asset HYG = axiom::text_asset::load("res/hygdata_v41.csv");
    std::vector<std::string> s = split(HYG.data, '\n');
    std::vector<std::vector<std::string>> s2;
    for(std::string& ss : s) {
        s2.push_back(split(ss, ','));
    }

    int index_x;
    int index_y;
    int index_z;
    int index_absmag;
    int index_ci;

    std::vector<star> stars;
    for(int i = 0; i < s2[0].size(); ++i) {
        if(s2[0][i] == "\"x\"") index_x = i;
        if(s2[0][i] == "\"y\"") index_y = i;
        if(s2[0][i] == "\"z\"") index_z = i;
        if(s2[0][i] == "\"absmag\"") index_absmag = i;
        if(s2[0][i] == "\"ci\"") index_ci = i;
    }

    vec3 origin = vec3(1.732589, -0.966715, -3.030307);

    for(uint i = 1; i < s2.size(); ++i) {
        float x = std::stof(s2[i][index_x]);
        float y = std::stof(s2[i][index_y]);
        float z = std::stof(s2[i][index_z]);
        float absmag = std::stof(s2[i][index_absmag]);

        float ci;
        if(s2[i][index_ci] == "") ci = 0.3f;
        else ci = std::stof(s2[i][index_ci]);

        vec3 pos = {x, y, z};
        pos -= origin;

        float dist = length(pos);
        float appmag = absmag + 5.0f * glm::log(dist) / glm::log(10.0f) - 5.0f;

        if(appmag < 6.0f) {
            star s;
            s.dir = pos;
            s.luminosity = appmag;
            s.color = color_from_bv(ci);
            
            stars.push_back(s);
        }
    }*/

    axiom::random32 rand(0xFF8F);
    std::vector<star> stars;

    for(int i = 0; i < num_stars; ++i) {
        star s;
        s.dir = rand.unit_vector();
        s.luminosity = rand();

        float col = rand() * 3;
        float f = glm::fract(col);
        if(col < 1.0f) {
            s.color = axiom::hsv_color(f, 1.0f, 1.0f);
        } else if(col < 2.0) {
            s.color = axiom::hsv_color(1.0f, 1.0f - f, 1.0f);
        } else {
            s.color = axiom::hsv_color(3.5f, f, 1.0f);
        }

        s.color = s.color * 0.25f + 0.75f;

        stars.push_back(s);
    }

    return stars;
}

struct star_vertex {
    vec3 direction;
    float luminosity;
};

axiom::vertices create_star_vertices(std::vector<star> stars) {
    axiom::vertices vertices;

    vertices.init();

    vertices.vertex_buffer_data(stars.data(), stars.size(), sizeof(star), axiom::usage_type::STATIC_DRAW);

    vertices.add_vertex_attribute(0, 3, axiom::var_type::FLOAT, false, sizeof(star), 0);
    vertices.add_vertex_attribute(1, 3, axiom::var_type::FLOAT, false, sizeof(star), sizeof(float) * 3);
    vertices.add_vertex_attribute(2, 3, axiom::var_type::FLOAT, false, sizeof(star), sizeof(float) * 6);

    return std::move(vertices);
}

void render_lines(uint camera, std::vector<vec3> points, std::vector<vec4> colors) {
    static axiom::vertices vertices;
    if (!vertices.initialized)
        vertices.init();

    axiom::transform3d camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera);
    axiom::camera3d& camera_cam = axiom::ecs.get_component<axiom::camera3d>(camera);
    mat4 view = axiom::get_view(camera_cam, camera_transform);
    mat4 proj = axiom::get_proj(camera_cam);

    std::vector<axiom::color_vertex3d> cvs;

    axiom::transform3d transform;
    transform.position = vec3(0.0f);
    transform.orientation = glm::identity<mat3>();

    mat4 model = axiom::get_model(transform, camera_transform);

    mat4 inv_proj = glm::inverse(proj);

    uint i = 0;
    for(int i = 0; i < points.size(); ++i) {
        axiom::color_vertex3d vertex;
        vertex.position = points[i];
        vertex.color = colors[i];

        cvs.push_back(vertex);
    }

    transform.orientation = glm::identity<mat3>();
    model = axiom::get_model(transform, camera_transform);

    vertices.vertex_buffer_data(cvs.data(), cvs.size(), sizeof(axiom::color_vertex3d), axiom::usage_type::STREAM_DRAW);
    vertices.add_vertex_attribute(0, 3, axiom::var_type::FLOAT, false, sizeof(axiom::color_vertex3d), 0);
    vertices.add_vertex_attribute(1, 4, axiom::var_type::FLOAT, false, sizeof(axiom::color_vertex3d), sizeof(float) * 3);
    vertices.add_vertex_attribute(2, 3, axiom::var_type::FLOAT, false, sizeof(axiom::color_vertex3d), sizeof(float) * 7);

    axiom::shader& shader = axiom::get_shader("color3d");
    vec3 light_dir = vec3(0.0f, 0.0f, 0.0f);

    shader.use();
    vertices.bind();

    axiom::push_uniform(0, &model);
    axiom::push_uniform(1, &view);
    axiom::push_uniform(2, &proj);
    // glUniform1f(3, msystem.light_contrast);

    vertices.draw_vertices_lines();
}

auto base_render = [](uint camera_entity, axiom::framebuffer& framebuffer) {
    static auto stars = create_stars(0x8000);
    static auto star_vertices = create_star_vertices(stars);
    static double start_time = axiom::get_time();
    
    static auto render_planet = [](axiom::framebuffer& framebuffer, uint camera_entity) {
        static axiom::vertices vertices = []() {
            axiom::vertices vertices;
            vertices.init();
            
            std::vector<vec2> vs = {
                vec2(-1.0f, -1.0f),
                vec2(1.0f, -1.0f),
                vec2(-1.0f, 1.0f),
                vec2(1.0f, 1.0f)};

            vs = {vs[0], vs[1], vs[3], vs[0], vs[3], vs[2]};

            vertices.vertex_buffer_data(vs.data(), vs.size(), sizeof(vec2), axiom::usage_type::STATIC_DRAW);
            vertices.add_vertex_attribute(0, 2, axiom::var_type::FLOAT, false, sizeof(vec2), 0);

            return std::move(vertices);
        }();
        
        axiom::camera3d& camera = axiom::ecs.get_component<axiom::camera3d>(camera_entity);
        axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity);

        axiom::transform3d grid_transform;
        grid_transform.position = vec3(-100000000.0f, 60000000.0f, 45000000.0f);
        grid_transform.orientation = glm::identity<mat3>();

        mat4 model = axiom::get_model(grid_transform, camera_transform);
        mat4 view = axiom::get_view(camera, camera_transform);
        mat4 proj = axiom::get_proj(camera);

        axiom::get_shader("planet").use();

        framebuffer.textures[framebuffer.depth_texture].bind(0);
        vertices.bind();
        
        axiom::get_texture("3d_noise").bind(0);
        axiom::push_uniform(0, &model);
        axiom::push_uniform(1, &view);
        axiom::push_uniform(2, &proj);
        axiom::push_uniform(3, 35035000.0f);
        axiom::push_uniform(4, float(axiom::get_time() - start_time));

        vertices.draw_vertices_triangles();
    };
    
    axiom::disable_depth_test();
    
    axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity);
    axiom::camera3d& camera = axiom::ecs.get_component<axiom::camera3d>(camera_entity);

    camera.aspect = vec2(framebuffer.size) / float(glm::min(framebuffer.size.x, framebuffer.size.y));
    
    auto& shader = axiom::get_shader("stars");

    shader.use();

    mat4 model = glm::identity<mat4>();
    mat4 view = axiom::get_view(camera, camera_transform);
    mat4 proj = axiom::get_proj(camera);
    ivec2 viewport_size = framebuffer.size;

    axiom::push_uniform(0, &model);
    axiom::push_uniform(1, &view);
    axiom::push_uniform(2, &proj);
    axiom::push_uniform(3, &viewport_size);

    star_vertices.draw_vertices_points();

    //

    axiom::enable_depth_test();

    //

    view = axiom::get_view(camera, camera_transform);
    proj = axiom::get_proj(camera);

    float light_contrast = 0.75f;

    // render shape

    axiom::enable_depth_test();

    auto& collector_color = axiom::ecs.collectors["color_mesh3d"];

    for(uint entity : collector_color.entities) {
        axiom::transform3d& transform = axiom::ecs.get_component<axiom::transform3d>(entity);
        axiom::color_mesh3d& mesh = axiom::ecs.get_component<axiom::color_mesh3d>(entity);

        mat4 model = axiom::get_model(transform, camera_transform);
        axiom::shader& color_shader = axiom::get_shader("colortex3d");

        vec3 light_dir = normalize(vec3(1.0f, 1.0f, 1.0f));

        //

        color_shader.use();

        axiom::get_texture("flat").bind(0);

        axiom::push_uniform(0, &model);
        axiom::push_uniform(1, &view);
        axiom::push_uniform(2, &proj);
        axiom::push_uniform(3, light_contrast);

        mesh.vertices->draw_vertices_triangles();
    }

    auto& collector_texture = axiom::ecs.collectors["texture_mesh3d"];

    for(uint entity : collector_texture.entities) {
        axiom::transform3d& transform = axiom::ecs.get_component<axiom::transform3d>(entity);
        axiom::texture_mesh3d& mesh = axiom::ecs.get_component<axiom::texture_mesh3d>(entity);

        mat4 model = axiom::get_model(transform, camera_transform);
        axiom::shader& texture_shader = axiom::get_shader("texture3d");

        vec3 light_dir = normalize(vec3(1.0f, 1.0f, 1.0f));

        //

        texture_shader.use();
        mesh.texture->bind(0);

        axiom::push_uniform(0, &model);
        axiom::push_uniform(1, &view);
        axiom::push_uniform(2, &proj);
        //glUniform1f(3, light_contrast);

        mesh.vertices->draw_vertices_triangles();
    }

    auto& collector_texture_range = axiom::ecs.collectors["texture_range_mesh3d"];

    for(uint entity : collector_texture_range.entities) {
        axiom::transform3d& transform = axiom::ecs.get_component<axiom::transform3d>(entity);
        axiom::texture_range_mesh3d& mesh = axiom::ecs.get_component<axiom::texture_range_mesh3d>(entity);

        mat4 model = axiom::get_model(transform, camera_transform);
        axiom::shader& texture_shader = axiom::get_shader("texture_range3d");

        //

        texture_shader.use();
        mesh.texture->bind(0);

        axiom::push_uniform(0, &model);
        axiom::push_uniform(1, &view);
        axiom::push_uniform(2, &proj);
        //glUniform1f(3, light_contrast);

        mesh.vertices->draw_vertices_triangles();
    }

    render_planet(framebuffer, camera_entity);
};

void render_grid(uint camera_entity, axiom::framebuffer& framebuffer) {
    axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity);
    axiom::camera3d& camera = axiom::ecs.get_component<axiom::camera3d>(camera_entity);

    static axiom::vertices vertices = []() {
        axiom::vertices vertices;
        vertices.init();

        std::vector<vec2> vs = {
            vec2(-1.0f, -1.0f),
            vec2(1.0f, -1.0f),
            vec2(-1.0f, 1.0f),
            vec2(1.0f, 1.0f)};

        vs = {vs[0], vs[1], vs[3], vs[0], vs[3], vs[2]};

        vertices.vertex_buffer_data(vs.data(), vs.size(), sizeof(vec2), axiom::usage_type::STATIC_DRAW);
        vertices.add_vertex_attribute(0, 2, axiom::var_type::FLOAT, false, sizeof(vec2), 0);

        return std::move(vertices);
    }();

    axiom::transform3d grid_transform;
    grid_transform.position = vec3(0.0f);
    grid_transform.orientation = glm::identity<mat3>();

    mat4 model = axiom::get_model(grid_transform, camera_transform);
    mat4 view = axiom::get_view(camera, camera_transform);
    mat4 proj = axiom::get_proj(camera);

    axiom::get_shader("grid3d").use();

    framebuffer.textures[framebuffer.depth_texture].bind(0);
    vertices.bind();

    axiom::push_uniform(0, &model);
    axiom::push_uniform(1, &view);
    axiom::push_uniform(2, &proj);
    axiom::push_uniform(3, vec3(axiom::max_float));

    vertices.draw_vertices_triangles();
}

std::function<void(axiom::framebuffer&, axiom::transform3d&, mat4, mat4, float)> shadow_func = [](axiom::framebuffer& fbuffer, axiom::transform3d& shadow_transform, mat4 view, mat4 proj, float pixel_size){
    fbuffer.bind();
    mat4 model = glm::identity<mat4>();

    axiom::enable_depth_test();
    //glCullFace(GL_FRONT);
    //glEnable(GL_CULL_FACE);
    //axiom::disable_cull_face();

    float light_contrast = 0.75f;

    // render shape


    auto& collector_color = axiom::ecs.collectors["color_mesh3d"];

    for(uint entity : collector_color.entities) {
        axiom::transform3d& transform = axiom::ecs.get_component<axiom::transform3d>(entity);
        axiom::color_mesh3d& mesh = axiom::ecs.get_component<axiom::color_mesh3d>(entity);

        mat4 model = axiom::get_model(transform, shadow_transform);
        axiom::shader& color_shader = axiom::get_shader("color3d");

        //

        color_shader.use();

        axiom::push_uniform(0, &model);
        axiom::push_uniform(1, &view);
        axiom::push_uniform(2, &proj);
        //glUniform1f(3, light_contrast);

        mesh.vertices->draw_vertices_triangles();
    }

    auto& collector_texture = axiom::ecs.collectors["texture_mesh3d"];

    for(uint entity : collector_texture.entities) {
        axiom::transform3d& transform = axiom::ecs.get_component<axiom::transform3d>(entity);
        axiom::texture_mesh3d& mesh = axiom::ecs.get_component<axiom::texture_mesh3d>(entity);

        mat4 model = axiom::get_model(transform, shadow_transform);
        axiom::shader& texture_shader = axiom::get_shader("texture3d");

        //

        texture_shader.use();
        mesh.texture->bind(0);

        axiom::push_uniform(0, &model);
        axiom::push_uniform(1, &view);
        axiom::push_uniform(2, &proj);
        //glUniform1f(3, light_contrast);

        mesh.vertices->draw_vertices_triangles();
    }
    
    auto& collector_texture_range = axiom::ecs.collectors["texture_range_mesh3d"];

    for(uint entity : collector_texture_range.entities) {
        axiom::transform3d& transform = axiom::ecs.get_component<axiom::transform3d>(entity);
        axiom::texture_range_mesh3d& mesh = axiom::ecs.get_component<axiom::texture_range_mesh3d>(entity);

        mat4 model = axiom::get_model(transform, shadow_transform);
        axiom::shader& texture_shader = axiom::get_shader("texture_range3d");

        //

        texture_shader.use();
        //mesh.texture->bind(0);
        //FLAG right here

        axiom::push_uniform(0, &model);
        axiom::push_uniform(1, &view);
        axiom::push_uniform(2, &proj);
        //glUniform1f(3, light_contrast);

        //mesh.vertices->draw_vertices_triangles();
        axiom::draw_triangles(0, 6);
    }

    //glDisable(GL_CULL_FACE);
};

terrain_generator gen;
axiom::texture planet_texture;

auto visualizer_render = [](uint camera_entity, axiom::framebuffer& framebuffer) {
    axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity);
    axiom::camera3d& camera = axiom::ecs.get_component<axiom::camera3d>(camera_entity);

    /*
    static std::vector<float> heights = []() {
        std::vector<float> ret(256 * 256, 0.0f);

        for(int y = 0; y < 256; ++y) {
            for(int x = 0; x < 256; ++x) {
                vec2 pos = vec2(x, y) / 256.0f;

                ret[y * 256 + x] = axiom::noise_gen::perlin_noise(vec3(pos, 0.523f), 0.25f, 4, 0xA6);
            }
        }

        return ret;
    }();
    
    static std::vector<vec3> vs = []() {
        std::vector<vec3> ret;

        for(int y = 0; y < 256; ++y) {
            for(int x = 0; x < 256; ++x) {
                vec3 pos_a = vec3((x + 0.5f) / 255.0f, (y + 0.5f) / 255.0f, 0.0f);
                vec3 pos_b = vec3((x + 1.5f) / 255.0f, (y + 0.5f) / 255.0f, 0.0f);
                vec3 pos_c = vec3((x + 0.5f) / 255.0f, (y + 1.5f) / 255.0f, 0.0f);
                vec3 pos_d = vec3((x + 1.5f) / 255.0f, (y + 1.5f) / 255.0f, 0.0f);

                ret.push_back(pos_a);
                ret.push_back(pos_b);
                ret.push_back(pos_d);
                ret.push_back(pos_a);
                ret.push_back(pos_d);
                ret.push_back(pos_c);
            }
        }
        
        return ret;
    }();

    static axiom::vertices vertices = []() {
        axiom::vertices ret;
        ret.init();

        ret.vertex_buffer_data(vs.data(), vs.size(), sizeof(vec3), axiom::usage_type::STATIC_DRAW);

        ret.add_vertex_attribute(0, 3, axiom::var_type::FLOAT, false, sizeof(vec3), 0);

        return std::move(ret);
    }();

    static axiom::texture texture;

    if(texture.id != 0xFFFFFFFF) texture.delete_texture();
    texture = axiom::texture((uint8_t*)heights.data(), {256, 256, 0}, GL_TEXTURE_2D, axiom::texture_format::RF);

    axiom::transform3d grid_transform;
    grid_transform.position = vec3(0.0f);
    grid_transform.orientation = glm::identity<mat3>();

    mat4 model = axiom::get_model(grid_transform, camera_transform);
    mat4 view = axiom::get_view(camera, camera_transform);
    mat4 proj = axiom::get_proj(camera);

    axiom::get_shader("heightmap").use();

    framebuffer.textures[framebuffer.depth_texture].bind(0);
    vertices.bind();
    
    axiom::push_uniform(0, &model);
    axiom::push_uniform(1, &view);
    axiom::push_uniform(2, &proj);
    texture.bind(0);

    vertices.draw_vertices_triangles();
    */
    
    // planet
    static axiom::vertices vertices = []() {
        axiom::vertices vertices;
        vertices.init();
        
        std::vector<vec2> vs = {
            vec2(-1.0f, -1.0f),
            vec2(1.0f, -1.0f),
            vec2(-1.0f, 1.0f),
            vec2(1.0f, 1.0f)};

        vs = {vs[0], vs[1], vs[3], vs[0], vs[3], vs[2]};

        vertices.vertex_buffer_data(vs.data(), vs.size(), sizeof(vec2), axiom::usage_type::STATIC_DRAW);
        vertices.add_vertex_attribute(0, 2, axiom::var_type::FLOAT, false, sizeof(vec2), 0);

        return std::move(vertices);
    }();

    axiom::transform3d grid_transform;
    grid_transform.position = vec3(0.0f);
    grid_transform.orientation = glm::identity<mat3>();

    mat4 model = axiom::get_model(grid_transform, camera_transform);
    mat4 view = axiom::get_view(camera, camera_transform);
    mat4 proj = axiom::get_proj(camera);

    axiom::get_shader("sphere").use();

    framebuffer.textures[framebuffer.depth_texture].bind(0);
    vertices.bind();
    
    //planet_texture.bind(0);
    axiom::push_uniform(0, &model);
    axiom::push_uniform(1, &view);
    axiom::push_uniform(2, &proj);

    vertices.draw_vertices_triangles();

    // terrain
    /*
    std::vector<float> heights = gen.get_heights();

    auto& vertices = axiom::get_vertices();

    std::vector<vec2> vs = {
        vec2(-1.0f, -1.0f),
        vec2(1.0f, -1.0f),
        vec2(-1.0f, 1.0f),
        vec2(1.0f, 1.0f)};

    vs = {vs[0], vs[1], vs[3], vs[0], vs[3], vs[2]};

    vertices.vertex_buffer_data(vs.data(), vs.size(), sizeof(vec2), axiom::usage_type::STATIC_DRAW);
    vertices.add_vertex_attribute(0, 2, axiom::var_type::FLOAT, false, sizeof(vec2), 0);

    axiom::transform3d grid_transform;
    grid_transform.position = vec3(0.0f);
    grid_transform.orientation = glm::identity<mat3>();

    mat4 model = axiom::get_model(grid_transform, camera_transform);
    mat4 view = axiom::get_view(camera, camera_transform);
    mat4 proj = axiom::get_proj(camera);

    axiom::get_shader("sphere").use();

    framebuffer.textures[framebuffer.depth_texture].bind(0);
    vertices.bind();
    
    planet_texture.bind(0);
    axiom::push_uniform(0, &model);
    axiom::push_uniform(1, &view);
    axiom::push_uniform(2, &proj);

    vertices.draw_vertices_triangles();
    */

    /*
    static axiom::vertices vertices;

    axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity);
    axiom::camera3d& camera = axiom::ecs.get_component<axiom::camera3d>(camera_entity);

    axiom::disable_depth_test(GL_DE

    //

    std::vector<axiom::color_vertex3d> colvs;
    for(vec3 v : vs) colvs.push_back(axiom::color_vertex3d(v, vec4(1.0f), vec3(0.0f)));
    if(!vertices.initialized) vertices.init();
    vertices.vertex_buffer_data(colvs.data(), colvs.size(), sizeof(axiom::color_vertex3d), axiom::usage_type::STREAM_DRAW);
    vertices.add_vertex_attribute(0, 3, axiom::var_type::FLOAT, false, sizeof(axiom::color_vertex3d), 0);
    vertices.add_vertex_attribute(1, 4, axiom::var_type::FLOAT, false, sizeof(axiom::color_vertex3d), sizeof(float) * 3);
    vertices.add_vertex_attribute(2, 3, axiom::var_type::FLOAT, false, sizeof(axiom::color_vertex3d), sizeof(float) * 7);

    mat4 view = axiom::get_view(camera, camera_transform);
    mat4 proj = axiom::get_proj(camera);

    //

    axiom::transform3d transform{
        .position = vec3(0.0f),
        .orientation = glm::identity<mat3>()
    };

    mat4 model = axiom::get_model(transform, camera_transform);
    axiom::shader& color_shader = axiom::get_shader("color3d");

    //

    color_shader.use();

    axiom::push_uniform(0, 1, false, &model);
    axiom::push_uniform(1, 1, false, &view);
    axiom::push_uniform(2, 1, false, &proj);

    vertices.draw_vertices_lines();
    */
};

int main(int argc, char **argv) {
    axiom::context ctx(ivec2(256), ivec2(512), 0, "Axiom", false);

    axiom::ui_init();
    axiom::render_init(&ctx);
    axiom::physics3d_init();

    {
        axiom::render_system& rsys = axiom::ecs.get_system<axiom::render_system>();
        axiom::ui_system& usys = axiom::ecs.get_system<axiom::ui_system>();

        axiom::text_asset vert;
        axiom::text_asset geom;
        axiom::text_asset frag;
        axiom::texture_asset texasset;

        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/ui.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/ui.frag");
        rsys.shaders.emplace("ui", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/ui_composite.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/ui_composite.frag");
        rsys.shaders.emplace("ui_composite", std::move(axiom::shader(vert, frag)));

        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/grid2d.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/grid2d.frag");
        rsys.shaders.emplace("grid2d", std::move(axiom::shader(vert, frag)));

        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/grid2d_visualizer.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/grid2d_visualizer.frag");
        rsys.shaders.emplace("grid2d_visualizer", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/grid3d.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/grid3d.frag");
        rsys.shaders.emplace("grid3d", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/color2d.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/color2d.frag");
        rsys.shaders.emplace("color2d", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/color3d.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/color3d.frag");
        rsys.shaders.emplace("color3d", std::move(axiom::shader(vert, frag)));

        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/colortex3d.vert");
        geom = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/colortex3d.geom");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/colortex3d.frag");
        rsys.shaders.emplace("colortex3d", std::move(axiom::shader(vert, geom, frag)));

        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/texture2d.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/texture2d.frag");
        rsys.shaders.emplace("texture2d", std::move(axiom::shader(vert, frag)));

        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/texture3d.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/texture3d.frag");
        rsys.shaders.emplace("texture3d", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/shadow.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/shadow.frag");
        rsys.shaders.emplace("shadow", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/test.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/test.frag");
        rsys.shaders.emplace("test", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/texture_range3d.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/texture_range3d.frag");
        rsys.shaders.emplace("texture_range3d", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/glyph.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/glyph.frag");
        rsys.shaders.emplace("glyph", std::move(axiom::shader(vert, frag)));

        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/skybox.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/skybox.frag");
        rsys.shaders.emplace("skybox", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/sphere.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/sphere.frag");
        rsys.shaders.emplace("sphere", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/planet.vert");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/planet.frag");
        rsys.shaders.emplace("planet", std::move(axiom::shader(vert, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/stars.vert");
        geom = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/stars.geom");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/stars.frag");
        rsys.shaders.emplace("stars", std::move(axiom::shader(vert, geom, frag)));
        
        vert = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/heightmap.vert");
        geom = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/heightmap.geom");
        frag = axiom::text_asset::load(rsys.resource_root + "/shaders/opengl/heightmap.frag");
        rsys.shaders.emplace("heightmap", std::move(axiom::shader(vert, geom, frag)));

        //

        texasset = axiom::texture_asset::load(rsys.resource_root + "/textures/ui.png");
        rsys.textures.emplace("ui", std::move(axiom::texture(texasset, axiom::texture_format::RGBA8)));

        texasset = axiom::texture_asset::load(rsys.resource_root + "/textures/tilesheet.png");
        rsys.textures.emplace("tilesheet", std::move(axiom::texture(texasset, axiom::texture_format::RGBA8)));
        
        texasset = axiom::texture_asset::load(rsys.resource_root + "/textures/test.png");
        rsys.textures.emplace("test", std::move(axiom::texture(texasset, axiom::texture_format::RGBA8)));
        
        texasset = axiom::texture_asset::load(rsys.resource_root + "/textures/flat.png");
        rsys.textures.emplace("flat", std::move(axiom::texture(texasset, axiom::texture_format::RGBA8, axiom::texture_filter::NEAREST, axiom::texture_filter::NEAREST, 6)));

        //

        std::vector<uint8_t> tex;
        tex.reserve(64 * 64 * 64);

        for(uint i = 0; i < 64 * 64 * 64; ++i) {
            vec3 pos = vec3(i % 64, (i / 64) % 64, i / 4096) + 0.5f;
            pos /= 64;

            float noise = axiom::noise_gen::perlin_noise(pos, ivec3(8), 1.0f / 8.0f, 3, 0xF1);

            tex.push_back(glm::clamp(int((noise * 0.5f + 0.5f) * 0x100), 0x0, 0xFF));
        }

        axiom::texture_asset3d texasset3d = axiom::texture_asset3d::load(tex, uvec3(64), 1);
        rsys.textures.emplace("3d_noise", std::move(axiom::texture(texasset3d, axiom::texture_format::R8, axiom::texture_filter::LINEAR, axiom::texture_filter::LINEAR, 2)));
    }

    axiom::physics_system3d& physics_system = axiom::ecs.get_system<axiom::physics_system3d>();
    physics_system.sim_active = false;

    axiom::render_system& render_system = axiom::ecs.get_system<axiom::render_system>();
    render_system.targets.reserve(5);
    
    {
        axiom::text_asset vert;
        axiom::text_asset geom;
        axiom::text_asset frag;
        axiom::texture_asset texasset;

    }

    //axiom::ecs.get_system<axiom::ui_system>().font_handler.process_ttf("res/Oxanium-Medium.ttf", "test");

    // create collectors
    axiom::signature sig;
    axiom::collector col;

    sig = axiom::update_signature<axiom::transform3d>();
    axiom::update_signature<axiom::color_mesh3d>(sig);
    col = axiom::collector(sig);
    axiom::ecs.create_collector("color_mesh3d", col);
    sig = axiom::update_signature<axiom::transform3d>();
    axiom::update_signature<axiom::texture_mesh3d>(sig);
    col = axiom::collector(sig);
    axiom::ecs.create_collector("texture_mesh3d", col);
    sig = axiom::update_signature<axiom::transform3d>();
    axiom::update_signature<axiom::texture_range_mesh3d>(sig);
    col = axiom::collector(sig);
    axiom::ecs.create_collector("texture_range_mesh3d", col);
    
    sig = axiom::update_signature<axiom::collider3d>();
    axiom::update_signature<axiom::transform3d>(sig);
    col = axiom::collector(sig);
    axiom::ecs.create_collector("collider3d", col);
    
    gen.init();
    //auto planet_asset = gen.render();
    //planet_texture.load(planet_asset, axiom::texture_format::RGBA8);

    //

    create_cuboid(vec3(0.0f), glm::identity<mat3>(), vec3(256.0f, 256.0f, 4.0f), vec3(0.75f, 0.75f, 0.75f), 0.0f);

    //
    
    axiom::random32 rand(0xFFF);

    mat3 ori = random_orientation(rand);

    uint prev = 0.0f;
    uint prev_e = 0;
    
    for(int i = 0; i < 3; ++i) {
        uint e = create_capsule(vec3(0.0f, 12.0f, 6.0f) + ori * vec3(0.0f, 0.0f, 1.125f * (i + 0.5f - 8 * 0.5f)), ori, vec2(0.25f, 1.0f), ivec2(8, 4), axiom::hsv_color(rand() * 0.125f + 2.25f, 0.65f, 1.0f), 2.0f);

        if(i != 0) {
            axiom::position_constraint pc;
            pc.vs = {vec3(1.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f), vec3(0.0f, 0.0f, 1.0f)};
            pc.a = prev_e;
            pc.b = e;

            pc.va = vec3(0.0f, 0.0f, 0.5625f);
            pc.vb = vec3(0.0f, 0.0f, -0.5625f);

            physics_system.constraints.push_back(std::make_unique<axiom::position_constraint>(pc));
        }

        prev_e = e;
    }
    
    ori = random_orientation(rand);
    create_capsule(vec3(0.0f, -12.0f, 6.0f), ori, vec2(0.25f, 16.0f), ivec2(10, 4), vec3(0.5f, 0.0f, 1.0f) * 0.65f + 0.35f, 16.0f);
    
    ori = random_orientation(rand);
    create_cube(vec3(12.0f, 0.0f, 6.0f), ori, axiom::sqrt3 * 3, vec3(1.0f, 0.0f, 0.5f) * 0.65f + 0.35f, 32.0f);
    
    ori = random_orientation(rand);
    create_capsule(vec3(-12.0f, 0.0f, 6.0f), ori, vec2(1.5f, 6.0f), ivec2(10, 4), vec3(1.0f, 0.75f, 0.0f) * 0.65f + 0.35f, 64.0f);

    {
        mat3 main_ori = random_orientation(rand);

        ivec3 array = ivec3(8);
        vec3 origin = vec3(0.0f, 0.0f, 4.0f);
        float size = axiom::sqrt3 * 0.25f;
        float sep = 0.35f;

        for(int x = 0; x < array.x; ++x) {
            for(int y = 0; y < array.y; ++y) {
                for(int z = 0; z < array.z; ++z) {
                    vec3 pos = vec3(x, y, z) + 0.5f - vec3(array) * 0.5f;
                    pos = main_ori * pos;

                    pos *= sep;
                    pos += origin;

                    float s = size;//glm::mix(rand(), size, min_size);

                    uint n = rand.next();
                    if(n % 16 < 16) {
                        vec3 color = axiom::hsv_color(rand() * 0.125f + 5.875f, 0.8f, 1.0f);

                        create_cube(pos, main_ori, s, color);
                    } else if(n % 16 < 12) {
                        vec3 color = axiom::hsv_color(rand() * 0.125f + 0.875f, 0.8f, 1.0f);

                        create_tetrahedron(pos, main_ori, s, color);
                    } else if(n % 16 < 14) {
                        vec3 color = axiom::hsv_color(rand() * 0.125f + 3.875f, 0.8f, 1.0f);
                        uint n = rand.next() % 5 + 3;

                        create_bipyramid(pos, main_ori, s, n, color);
                    } else if(n % 16 < 15) {
                        vec3 color = axiom::hsv_color(rand() * 0.125f + 0.3f, 0.8f, 1.0f);

                        create_dodecahedron(pos, main_ori, s, color);
                    } else if(n % 16 < 16) {
                        vec3 color = axiom::hsv_color(rand() * 0.125f + 3.0f, 0.8f, 1.0f);

                        create_icosahedron(pos, main_ori, s, color);
                    }
                }
            }
        }
    }

    //

    // create and initialize camera
    uint camera_entity = axiom::ecs.insert_entity();

    axiom::camera3d cam;
    cam.fov = 90.0f;
    cam.near = 0.01f;
    cam.aspect = vec2(1.0f, 1.0f);
    axiom::ecs.insert_component(camera_entity, cam);

    axiom::transform3d transform;
    transform.position = vec3(0.0f, 0.0f, 8.0f);
    transform.orientation = glm::identity<mat3>();
    axiom::ecs.insert_component(camera_entity, transform);

    transform.position = vec3(1.0f, 0.0f, 1.0f);
    
    uint camera_entity_vis = axiom::ecs.insert_entity();
    axiom::ecs.insert_component(camera_entity_vis, cam);
    axiom::ecs.insert_component(camera_entity_vis, transform);

    static uint camera_entity_2d = axiom::ecs.insert_entity();
    
    axiom::transform2d camera_transform_2d = {vec2(0.0f), glm::identity<mat2>()};
    axiom::camera2d camera_2d;
    axiom::ecs.insert_component(camera_entity_2d, camera_transform_2d);
    axiom::ecs.insert_component(camera_entity_2d, camera_2d);

    static std::vector<float> tableau;
    static std::vector<float> tableau2;
    static uint num_equations = 0;
    static uint num_variables = 0;
    
    auto target_callbackx = [](axiom::render_target& target) {
        static axiom::vertices vertices = []() {
            axiom::vertices vertices;
            vertices.init();

            std::vector<vec2> vs = {
            vec2(-1.0f, -1.0f),
            vec2(1.0f, -1.0f),
            vec2(-1.0f, 1.0f),
            vec2(1.0f, 1.0f)};

            vs = {vs[0], vs[1], vs[3], vs[0], vs[3], vs[2]};

            vertices.vertex_buffer_data(vs.data(), vs.size(), sizeof(vec2), axiom::usage_type::STATIC_DRAW);
            vertices.add_vertex_attribute(0, 2, axiom::var_type::FLOAT, false, sizeof(vec2), 0);
            
            return std::move(vertices);
        }();

        axiom::transform2d& camera_transform = axiom::ecs.get_component<axiom::transform2d>(camera_entity_2d);
        axiom::camera2d& camera = axiom::ecs.get_component<axiom::camera2d>(camera_entity_2d);

        camera.aspect = vec2(target.size) / (float)glm::min(target.size.x, target.size.y);

        mat4 view = axiom::get_view(camera, camera_transform);
        mat4 proj = axiom::get_proj(camera);

        axiom::get_shader("grid2d_visualizer").use();

        vertices.bind();

        axiom::push_uniform(0, &view);
        axiom::push_uniform(1, &proj);
        axiom::push_uniform(2, &target.size);
        axiom::push_uniform(3, &num_equations);
        axiom::push_uniform(4, &num_variables);
        axiom::push_uniform(5, num_equations * num_variables, tableau.data());
        axiom::push_uniform(75, num_equations * num_variables, tableau2.data());

        vertices.draw_vertices_triangles();
    };

    auto formatx = {axiom::texture_format::RGBA8, axiom::texture_format::RGBA8, axiom::texture_format::RGBA8, axiom::texture_format::DEPTHF};
    auto attachmentx = {axiom::texture_attachment::COLOR0, axiom::texture_attachment::COLOR1, axiom::texture_attachment::COLOR2, axiom::texture_attachment::DEPTH};
    axiom::render_target* visualizer_target = axiom::render_target::create(
        target_callbackx,
        ivec2(512),
        formatx,
        attachmentx, {}
    );

    // create objects

    world_params params {
        .radii = vec3(1200000.0f),
        .position = vec3(-5500000.0f, 800000.0f, 1000000.0f),
        .amplitude = 7500.0f,
        .tidal = true,

        .num_chunks = 5,
        .num_tiles = 16,
        
        .seed = 0xF1
     };
    make_world(params);
    
    params = world_params{
        .radii = vec3(500000.0f),
        .position = vec3(-10000000.0f, -4000000.0f, 1250000.0f),
        .amplitude = 4000.0f,
        .tidal = false,

        .num_chunks = 5,
        .num_tiles = 16,

        .seed = 0x7F,

        .colors = {
            axiom::hsv_color(5.85, 0.3, 0.2),
            axiom::hsv_color(5.85, 0.3, 0.19),
            axiom::hsv_color(5.85, 0.3, 0.35),
            axiom::hsv_color(5.85, 0.3, 0.35)
        }
    };
    make_world(params);

    // create target callback and pass in camera

    static bool do_render_grid = false;

    auto target_callback = [&ctx, camera_entity](axiom::render_target& target) {
        target.framebuffer.bind();
        target.framebuffer.clear(vec4(0.0f, 0.0f, 0.0f, 1.0f));

        axiom::camera3d& camera = axiom::ecs.get_component<axiom::camera3d>(camera_entity);
        camera.aspect = target.size;

        base_render(camera_entity, target.framebuffer);

        target.shadow->call();

        //render_skybox(camera_entity, target.framebuffer);
        if(do_render_grid) render_grid(camera_entity, target.framebuffer);

        axiom::physics_system3d& physics_system = axiom::ecs.get_system<axiom::physics_system3d>();

        if(debug_mode) {
            std::vector<vec3> origins;
            std::vector<vec4> textures;
            std::vector<vec4> colors;
            std::vector<vec2> sizes;

            std::vector<vec3> points;
            std::vector<vec4> pcolors;

            for(uint entity : axiom::ecs.collectors["collider3d"].entities) {
                axiom::transform3d& transform = axiom::ecs.get_component<axiom::transform3d>(entity);
                axiom::collider3d& collider = axiom::ecs.get_component<axiom::collider3d>(entity);

                origins.push_back(transform.position);
                textures.push_back(vec4(3, 0, 5, 5));
                colors.push_back(vec4(1.0f));
                sizes.push_back(vec2(5, 5));

                points.push_back(transform.position);
                pcolors.push_back(vec4(1.0f, 1.0f, 0.0f, 1.0f));
                glm::vec3 angular_velocity = (transform.orientation * collider.inverse_inertia_tensor * transpose(transform.orientation)) * collider.angular_momentum;
                
                points.push_back(transform.position + angular_velocity);
                pcolors.push_back(vec4(1.0f, 1.0f, 0.0f, 1.0f));
            }

            for(auto& constraint : physics_system.constraints) {
                axiom::position_constraint* pconstraint = dynamic_cast<axiom::position_constraint*>(constraint.get());
                if(pconstraint && pconstraint->b != axiom::NULL_ENTITY) {
                    axiom::transform3d& transform_a = axiom::ecs.get_component<axiom::transform3d>(pconstraint->a);
                    axiom::transform3d& transform_b = axiom::ecs.get_component<axiom::transform3d>(pconstraint->b);
                    axiom::collider3d& collider_a = axiom::ecs.get_component<axiom::collider3d>(pconstraint->a);
                    axiom::collider3d& collider_b = axiom::ecs.get_component<axiom::collider3d>(pconstraint->b);

                    vec3 pos_a = pconstraint->va;
                    vec3 pos_b = pconstraint->vb;

                    pos_a = transform_a.orientation * pos_a + transform_a.position;
                    pos_b = transform_b.orientation * pos_b + transform_b.position;
                    //

                    origins.push_back(pos_a);
                    textures.push_back(vec4(8, 5, 5, 5));
                    colors.push_back(vec4(1.0f));
                    sizes.push_back(vec2(5, 5));
                    
                    origins.push_back(pos_b);
                    textures.push_back(vec4(8, 5, 5, 5));
                    colors.push_back(vec4(1.0f));
                    sizes.push_back(vec2(5, 5));
                    
                    points.push_back(pos_a);
                    pcolors.push_back(vec4(1.0f, 1.0f, 0.0f, 1.0f));
                    points.push_back(pos_a + collider_a.get_velocity(pos_a - transform_a.position));
                    pcolors.push_back(vec4(1.0f, 1.0f, 0.0f, 1.0f));
                    
                    points.push_back(pos_b);
                    pcolors.push_back(vec4(1.0f, 1.0f, 0.0f, 1.0f));
                    points.push_back(pos_b + collider_b.get_velocity(pos_b - transform_b.position));
                    pcolors.push_back(vec4(1.0f, 1.0f, 0.0f, 1.0f));
                }
            }

            axiom::disable_depth_test();

            render_billboards(camera_entity, origins, textures, colors, sizes, target.framebuffer.size, axiom::get_texture("ui"));
            render_lines(camera_entity, points, pcolors);

            axiom::enable_depth_test();
        }
    };

    
    auto vrender_callback = [&ctx, camera_entity_vis](axiom::render_target& target) {
        target.framebuffer.bind();
        target.framebuffer.clear(vec4(0.0f, 0.0f, 0.0f, 1.0f));

        axiom::camera3d& camera = axiom::ecs.get_component<axiom::camera3d>(camera_entity_vis);
        camera.aspect = target.size;

        //visualizer_render(camera_entity_vis, target.framebuffer);

        //render_grid(camera_entity_vis, target.framebuffer);
    };

    auto widget_callback = [camera_entity, &ctx](axiom::render_widget *self) {
        static bool movement_capture = false;
        static bool raycast_capture = false;
        static float movement_speed = 8.0f;

        static uint constraint_index = 0xFFFFFFFF;
        static float constraint_dist = 0.0f;
        
        axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity);
        axiom::ui_system& ui_system = axiom::ecs.get_system<axiom::ui_system>();
        axiom::render_system& render_system = axiom::ecs.get_system<axiom::render_system>();
        auto& psystem = axiom::ecs.get_system<axiom::physics_system3d>();

        if(ui_system.click_capture == self->self) {
            if(render_system.ctx->input_map[axiom::input_code::KEY_LEFT_CTRL]) {
                if(raycast_capture == false) {
                    raycast_capture = true;
                    
                    axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity);
                    axiom::camera3d& camera_cam = axiom::ecs.get_component<axiom::camera3d>(camera_entity);

                    //

                    vec2 screen_pos = (render_system.ctx->cursor_pos - self->position) / self->size;
                    screen_pos = screen_pos * 2.0f - 1.0f;

                    vec4 vertex = vec4(screen_pos, 0.5f, 1.0f);

                    mat4 proj = axiom::get_proj(camera_cam);
                    mat4 inv_proj = glm::inverse(proj);

                    vertex = inv_proj * vertex;
                    vertex /= vertex.w;

                    vec3 dir = glm::normalize(camera_transform.orientation * vertex.xyz());

                    //

                    psystem.gravity = [](vec3 pos) {
                        return vec3(0.0f, 0.0f, 1.0f) * -9.81f;
                    };

                    uint hit;
                    uint shape_hit;
                    vec3 normal;
                    vec3 point;
                    std::unordered_set<uint> mask;

                    psystem.raycast(camera_transform.position, dir, 1.0f, 20.0f, 0.0f, mask, &hit, &shape_hit, &normal, &point);

                    axiom::param_collider = hit;
                    //render_points_shape = hit;

                    if(hit != axiom::NULL_ENTITY) {
                        axiom::position_constraint pc;
                        pc.vs = {vec3(1.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f), vec3(0.0f, 0.0f, 1.0f)};
                        pc.a = hit;

                        axiom::transform3d& target_transform = axiom::ecs.get_component<axiom::transform3d>(hit);
                        pc.va = transpose(target_transform.orientation) * (point - target_transform.position);
                        pc.vb = point;
                        //pc.max_impulse = axiom::ecs.get_component<axiom::collider3d>(hit).mass * 30.0f * psystem.physics_step * 2.0f;

                        constraint_dist = length(point - camera_transform.position);

                        constraint_index = psystem.constraints.size();
                        psystem.constraints.push_back(std::make_unique<axiom::position_constraint>(pc));
                    }
                }
            } else {
                if(movement_capture == false && raycast_capture == false) {
                    render_system.ctx->disable_cursor();
                    movement_capture = true;
                }
            }
        } else {
            if(raycast_capture && constraint_index != 0xFFFFFFFF) {
                auto& psystem = axiom::ecs.get_system<axiom::physics_system3d>();
                psystem.constraints.erase(psystem.constraints.begin() + constraint_index);

                constraint_index = 0xFFFFFFFF;
            }

            if(movement_capture) render_system.ctx->show_cursor();
            movement_capture = false;
            raycast_capture = false;
        }

        if(ui_system.hover_capture == self->self) {
            if(render_system.ctx->scroll_delta != 0.0f) {
                movement_speed *= pow(2, render_system.ctx->scroll_delta * 0.5f);
            }
        }

        if(ui_system.click_capture == self->self) {
            if(movement_capture) {
                glm::vec3 raw_movement = {0, 0, 0};
                float rotate_value = 0.0f;

                vec3 rotate = vec3(0.0f);
                rotate.x = -render_system.ctx->cursor_delta.x;
                rotate.y = -render_system.ctx->cursor_delta.y;

                if(render_system.ctx->input_map[axiom::input_code::KEY_Q]) {
                    rotate.z -= 1;
                }
                if(render_system.ctx->input_map[axiom::input_code::KEY_E]) {
                    rotate.z += 1;
                }

                //

                if(render_system.ctx->input_map[axiom::input_code::KEY_A]) {
                    raw_movement.x -= 1;
                }
                if(render_system.ctx->input_map[axiom::input_code::KEY_D]) {
                    raw_movement.x += 1;
                } 
                if(render_system.ctx->input_map[axiom::input_code::KEY_S]) {
                    raw_movement.z += 1;
                }
                if(render_system.ctx->input_map[axiom::input_code::KEY_W]) {
                    raw_movement.z -= 1;
                }
                if(render_system.ctx->input_map[axiom::input_code::KEY_SPACE]) {
                    raw_movement.y += 1;
                }
                if(render_system.ctx->input_map[axiom::input_code::KEY_LEFT_SHIFT]) {
                    raw_movement.y -= 1;
                }

                //

                float len = length(raw_movement);
                if(len != 0.0f) raw_movement = glm::normalize(raw_movement);
                
                glm::vec3 translation_vec = camera_transform.orientation * raw_movement;
                
                vec3 dir = -camera_transform.orientation[2];
                vec3 u = camera_transform.orientation[1];
                glm::mat3 rotate_y_mat = (mat3)glm::rotate(float(2 * axiom::pi * (1.0 / 1024) * rotate.y), glm::normalize(glm::cross(u, dir)));
                glm::mat3 rotate_x_mat = (mat3)glm::rotate(float(2 * axiom::pi * (1.0 / 1024) * rotate.x), u);
                glm::mat3 rotate_z_mat = (mat3)glm::rotate(float(2 * axiom::pi * (1.0 / 128) * rotate.z * (axiom::ecs.delta_time * 60)), dir);

                camera_transform.orientation = rotate_z_mat * rotate_x_mat * rotate_y_mat * camera_transform.orientation;
                camera_transform.position += translation_vec * (float)axiom::ecs.delta_time * movement_speed;
            } else if(raycast_capture && constraint_index != 0xFFFFFFFF) {
                uint camera = camera_entity;
                axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera);
                axiom::camera3d& camera_cam = axiom::ecs.get_component<axiom::camera3d>(camera);

                //

                vec2 screen_pos = (render_system.ctx->cursor_pos - self->position) / self->size;
                screen_pos = screen_pos * 2.0f - 1.0f;

                vec4 vertex = vec4(screen_pos, 0.5f, 1.0f);

                mat4 proj = axiom::get_proj(camera_cam);
                mat4 inv_proj = glm::inverse(proj);

                vertex = inv_proj * vertex;
                vertex /= vertex.w;

                vec3 dir = glm::normalize(camera_transform.orientation * vertex.xyz());

                vec3 new_point = camera_transform.position + dir * constraint_dist;
                
                //

                auto& psystem = axiom::ecs.get_system<axiom::physics_system3d>();

                axiom::position_constraint* c = dynamic_cast<axiom::position_constraint*>(psystem.constraints[constraint_index].get());
                c->vb = new_point;
            }
        }
    };
    
    
    auto visualizer_callback = [camera_entity_vis, &ctx](axiom::render_widget *self) {
        static bool movement_capture = false;
        static float zoom = sqrt(2.0f * 1.5f);
        static float angle_x = 0.0f;
        static float angle_y = 0.0f;
        
        axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity_vis);
        axiom::ui_system& ui_system = axiom::ecs.get_system<axiom::ui_system>();
        axiom::render_system& render_system = axiom::ecs.get_system<axiom::render_system>();

        if(ui_system.click_capture == self->self) {
            if(movement_capture == false) {
                render_system.ctx->disable_cursor();
                movement_capture = true;
            }
        } else {
            if(movement_capture) render_system.ctx->show_cursor();
            movement_capture = false;
        }

        if(ui_system.hover_capture == self->self) {
            if(render_system.ctx->scroll_delta != 0.0f) {
                zoom *= pow(2, -render_system.ctx->scroll_delta * 0.5f);
            }
        }

        mat3 rot_mat = glm::identity<mat3>();

        if(ui_system.click_capture == self->self) {
            if(movement_capture) {
                glm::vec3 raw_movement = {0, 0, 0};
                float rotate_value = 0.0f;

                vec3 rotate = vec3(0.0f);
                rotate.x = -render_system.ctx->cursor_delta.x;
                rotate.y = -render_system.ctx->cursor_delta.y;

                if(render_system.ctx->input_map[axiom::input_code::KEY_Q]) {
                    rotate.z -= 1;
                }
                if(render_system.ctx->input_map[axiom::input_code::KEY_E]) {
                    rotate.z += 1;
                }

                //

                float len = length(raw_movement);
                if(len != 0.0f) raw_movement = glm::normalize(raw_movement);
                
                glm::vec3 translation_vec = camera_transform.orientation * raw_movement;
                
                vec3 dir = -camera_transform.orientation[2];
                vec3 u = camera_transform.orientation[1];
                angle_x += float(2 * axiom::pi * (1.0 / 1024) * rotate.x);
                angle_y += float(2 * axiom::pi * (1.0 / 1024) * rotate.y);
            }
        }

        angle_y = glm::clamp(angle_y, axiom::pi * -0.49f, axiom::pi * 0.49f);
        angle_x = glm::mod(angle_x, axiom::pi * 2.0f);

        //

        vec3 new_pos = vec3(cos(angle_x) * cos(angle_y), sin(angle_x) * cos(angle_y), sin(angle_y));

        vec3 up = vec3(0.0f, 0.0f, 1.0f);
        up = normalize(up - new_pos * dot(up, new_pos));

        vec3 right = cross(up, new_pos);
        
        camera_transform.orientation = mat3(right, up, new_pos);
        camera_transform.position = new_pos * zoom;
    };

    //

    std::vector<axiom::texture_format> format;
    std::vector<axiom::texture_attachment> attachment;

    format = {axiom::texture_format::RGBA8, axiom::texture_format::RGBA8, axiom::texture_format::RGBA8, axiom::texture_format::DEPTHF};
    attachment = {axiom::texture_attachment::COLOR0, axiom::texture_attachment::COLOR1, axiom::texture_attachment::COLOR2, axiom::texture_attachment::DEPTH};
    axiom::render_target* rt = axiom::render_target::create(
        target_callback,
        ivec2(512),
        format,
        attachment, {}
    );
    
    axiom::render_target* rtv = axiom::render_target::create(
        vrender_callback,
        ivec2(512),
        format,
        attachment, {}
    );
    
    axiom::shadow_renderer::create(6, 8.0f, 1.0f / 16.0f, 2048, camera_entity, rt, shadow_func);
    
    static axiom::ui_system& ui_system = axiom::ecs.get_system<axiom::ui_system>(); 
    
    //create_ui(camera_entity);

    ulong widget0;
    ulong widget1;
    ulong widget2;
    ulong widget3;

    {
        ui_system.font_handler.process(render_system.resource_root + "/fonts/axiom-large.bdf", "test");

        axiom::screen_widget::insert("Axiom", axiom::color_rose, &ctx);
        axiom::split_widget::insert(axiom::split_layout::HORIZONTAL, {axiom::split_mode::SCALE, axiom::split_mode::SCALE});
        axiom::panel_widget::insert();

        ui_system.buffer(vec4(0.0f, 0.0f, 0.0f, 2.0f));
        axiom::tab_widget::insert(20, 2, {
            axiom::tab{
                .label = "Scene",
                .width = 80.0f,
                .color = axiom::color_rose,
                .swap_in = [&](axiom::tab_widget* self) {
                    ui_system.input_set(self->self);
                    ui_system.buffer(vec4(0.0f, 0.0f, 0.0f, 2.0f));
                    ui_system.position(axiom::position_mode::TOP_LEFT);

                    axiom::panel_widget::insert();
                    ui_system.buffer(vec4(0.0f));
                    
                    axiom::scroll_widget::insert(6.0f, true);
                    ui_system.buffer(vec4(6.0f));

                    axiom::grid_widget::insert(3);
                    ui_system.position(axiom::position_mode::CENTER_LEFT);
                    
                    ui_system.buffer(vec4(12.0f));

                    axiom::text_widget::insert("Light Altitude", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(-90.0f, 90.0f), 0.0f, 35.0f, "", 
                        [](axiom::slider_widget& self) {
                            if(self.pressed) {
                                axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->altitude = self.current_value;
                            } else {
                                self.current_value = axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->altitude;
                            }
                            
                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );

                    axiom::text_widget::insert("Light Azimuth", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(-180.0f, 180.0f), 0.0f, 0.0f, "", 
                        [](axiom::slider_widget& self) {
                            if(self.pressed) {
                                axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->azimuth = self.current_value;
                            } else {
                                self.current_value = axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->azimuth;
                            }
                            
                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    
                    axiom::text_widget::insert("Light Contrast", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 1.0f), 0.0f, 1.0f, "", 
                        [](axiom::slider_widget& self) {
                            if(self.pressed) {
                                axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->contrast = self.current_value;
                            } else {
                                self.current_value = axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->contrast;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    
                    axiom::text_widget::insert("Pixel Size", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(1.0f, 64.0), 1.0f, 16.0f, "", 
                        [](axiom::slider_widget& self) {
                            if(self.pressed) {
                                axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->base_pixel_size = 1.0f / self.current_value;
                            } else {
                                self.current_value = 1.0f / axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->base_pixel_size;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    
                    axiom::text_widget::insert("Cascade Scale", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(2.0f, 16.0f), 1.0f, 8.0f, "", 
                        [](axiom::slider_widget& self) {
                            if(self.pressed) {
                                axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->cascade_factor = self.current_value;
                            } else {
                                self.current_value = axiom::ecs.get_system<axiom::render_system>().shadow_renderers[0]->cascade_factor;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    
                    axiom::text_widget::insert("Grid", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    ui_system.position(axiom::position_mode::CENTER);
                    axiom::checkbox_widget::insert(vec2(16.0f), axiom::color_red, false, 
                        [](axiom::checkbox_widget& self) {
                            if(self.checked) do_render_grid = true;
                            else do_render_grid = false;
                        }
                    );

                    ui_system.position(axiom::position_mode::TOP_LEFT);
                    //
                    
                    axiom::text_widget::insert("widget 0 min", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 500.0f), 1.0f, 8.0f, "", 
                        [&widget0](axiom::slider_widget& self) {
                            auto& w = ui_system.widgets[widget0];
                            
                            if(self.pressed) {
                                w->min_width = self.current_value;
                            } else {
                                self.current_value = w->min_width;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    
                    axiom::text_widget::insert("widget 0 max", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 500.0f), 1.0f, 8.0f, "", 
                        [&widget0](axiom::slider_widget& self) {
                            auto& w = ui_system.widgets[widget0];
                            
                            if(self.pressed) {
                                w->max_width = self.current_value;
                            } else {
                                self.current_value = w->max_width;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    
                    axiom::text_widget::insert("widget 1 min", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 500.0f), 1.0f, 8.0f, "", 
                        [&widget1](axiom::slider_widget& self) {
                            auto& w = ui_system.widgets[widget1];
                            
                            if(self.pressed) {
                                w->min_width = self.current_value;
                            } else {
                                self.current_value = w->min_width;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );

                    axiom::text_widget::insert("widget 1 max", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 500.0f), 1.0f, 8.0f, "", 
                        [&widget1](axiom::slider_widget& self) {
                            auto& w = ui_system.widgets[widget1];
                            
                            if(self.pressed) {
                                w->max_width = self.current_value;
                            } else {
                                self.current_value = w->max_width;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );

                    /*
                    
                    axiom::text_widget::insert("widget 2 min", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 500.0f), 1.0f, 8.0f, "", 
                        [&widget2](axiom::slider_widget& self) {
                            auto& w = ui_system.widgets[widget2];
                            
                            if(self.pressed) {
                                w->min_width = self.current_value;
                            } else {
                                self.current_value = w->min_width;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );

                    axiom::text_widget::insert("widget 2 max", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 500.0f), 1.0f, 8.0f, "", 
                        [&widget2](axiom::slider_widget& self) {
                            auto& w = ui_system.widgets[widget2];
                            
                            if(self.pressed) {
                                w->max_width = self.current_value;
                            } else {
                                self.current_value = w->max_width;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    
                    axiom::text_widget::insert("widget 3 min", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 500.0f), 1.0f, 8.0f, "", 
                        [&widget3](axiom::slider_widget& self) {
                            auto& w = ui_system.widgets[widget3];
                            
                            if(self.pressed) {
                                w->min_width = self.current_value;
                            } else {
                                self.current_value = w->min_width;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    
                    axiom::text_widget::insert("widget 3 max", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(0.0f, 500.0f), 1.0f, 8.0f, "", 
                        [&widget3](axiom::slider_widget& self) {
                            auto& w = ui_system.widgets[widget3];
                            
                            if(self.pressed) {
                                w->max_width = self.current_value;
                            } else {
                                self.current_value = w->max_width;
                            }

                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                    */
                    

                    ui_system.input_step();

                    uint w = axiom::debug_grid_widget::insert(true);

                    axiom::debug_grid_widget& grid_widget = *reinterpret_cast<axiom::debug_grid_widget*>(ui_system.widgets[w].get());
                    grid_widget.num_columns = 2;

                    /*
                    widget0 = axiom::debug_widget::insert(vec2(0, 0), axiom::max_float * 0.001, axiom::color_magenta);
                    ui_system.set_attrib(vec2(0.0f, -1), vec2(500.0f, -1), vec2(2.0f));
                    grid_widget.set_location({0, 1}, {2, 1});
                    
                    widget1 = axiom::debug_widget::insert(vec2(0, 0), axiom::max_float * 0.001, axiom::color_orange);
                    ui_system.set_attrib(vec2(0.0f, -1), vec2(500.0f, -1), vec2(2.0f));
                    grid_widget.set_location({2, 1}, {1, 1});
                    */
                    
                    widget0 = axiom::debug_widget::insert(vec2(0, 0), axiom::max_float * 0.001, axiom::color_red);
                    ui_system.set_attrib(vec2(0.0f, -1), vec2(500.0f, -1), vec2(1.0f));
                    grid_widget.set_location({0, 0}, {1, 1});
                    
                    widget1 = axiom::debug_widget::insert(vec2(0, 0), axiom::max_float * 0.001, axiom::color_blue);
                    ui_system.set_attrib(vec2(0.0f, -1), vec2(500.0f, -1), vec2(3.0f));
                    grid_widget.set_location({1, 0}, {1, 1});
                }
            },
            axiom::tab{
                .label = "Physics",
                .width = 80.0f,
                .color = axiom::color_rose,
                .swap_in = [&](axiom::tab_widget* self) {
                    ui_system.input_set(self->self);
                    ui_system.buffer(vec4(0.0f, 0.0f, 0.0f, 2.0f));
                    ui_system.position(axiom::position_mode::TOP_LEFT);

                    axiom::panel_widget::insert();
                    ui_system.buffer(vec4(0.0f));

                    axiom::scroll_widget::insert(6.0f, true);
                    ui_system.buffer(vec4(6.0f));

                    axiom::grid_widget::insert(3);
                    ui_system.position(axiom::position_mode::CENTER_LEFT);

                    axiom::text_widget::insert("Substeps Per Frame", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(1, 32), 1.0f, 0.0f, "", 
                        [](axiom::slider_widget& self) {
                            if(self.pressed) {
                                axiom::ecs.get_system<axiom::physics_system3d>().substeps = self.current_value;
                            } else {
                                self.current_value = axiom::ecs.get_system<axiom::physics_system3d>().substeps;
                            }
                            
                            self.text.string = axiom::to_base(int64_t(self.current_value), 10);
                        }
                    );

                    axiom::text_widget::insert("Iterations Per Substep", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(1, 32), 1.0f, 0.0f, "", 
                        [](axiom::slider_widget& self) {
                            if(self.pressed) {
                                axiom::ecs.get_system<axiom::physics_system3d>().iterations = self.current_value;
                            } else {
                                self.current_value = axiom::ecs.get_system<axiom::physics_system3d>().iterations;
                            }
                            
                            self.text.string = axiom::to_base(int64_t(self.current_value), 10);
                        }
                    );
                    
                    axiom::text_widget::insert("Physics FPS", axiom::text_alignment::LEFT, false);
                    axiom::spacer_widget::insert(vec2(0.0f), vec2(axiom::max_float));
                    axiom::slider_widget::insert(vec2(256.0f, 16.0f), 8.0f, axiom::color_rose, vec2(8, 128), 0.0f, 0.0f, "", 
                        [](axiom::slider_widget& self) {
                            if(self.pressed) {
                                axiom::ecs.get_system<axiom::physics_system3d>().fps = self.current_value;
                            } else {
                                self.current_value = axiom::ecs.get_system<axiom::physics_system3d>().fps;
                            }
                            
                            self.text.string = axiom::to_base(self.current_value, 10, 3);
                        }
                    );
                }
            }
        });

        ui_system.input_step(2);
        
        ui_system.buffer(vec4(0.0f));
        axiom::panel_widget::insert();
        axiom::render_widget::insert(rt, 0, widget_callback);

        ui_system.buffer(vec4(4.0f));
        axiom::column_widget::insert();
        //axiom::match_widget::insert(vec4(0.35f, 0.35f, 0.35f, 0.35f), true);

        axiom::text_widget::insert(
            "", axiom::text_alignment::LEFT, false,
            [](std::string prev) {
                static double elapsed_time = 0.0f;
                static int frames = 0;

                elapsed_time += axiom::ecs.delta_time;
                ++frames;

                if(elapsed_time > 1.0f) {
                    float fps = frames / elapsed_time;
                    frames = 0;
                    elapsed_time = 0.0;

                    return "FPS: " + axiom::to_base(fps, 10, 3);
                } else {
                    return prev;
                }
            }
        );
        axiom::text_widget::insert(
            "", axiom::text_alignment::LEFT, false,
            [camera_entity](std::string prev) {
                axiom::transform3d& camera_transform = axiom::ecs.get_component<axiom::transform3d>(camera_entity);

                return "position: " + axiom::to_base(camera_transform.position.x, 10, 3) + " " + axiom::to_base(camera_transform.position.y, 10, 3) + " " + axiom::to_base(camera_transform.position.z, 10, 3);
            }
        );

        ui_system.input_step(1);

        //

        ui_system.position(axiom::position_mode::TOP_RIGHT);
        ui_system.buffer(vec4(6.0f));
        axiom::column_widget::insert();
        axiom::row_widget::insert();

        axiom::button_widget::insert(vec2(32.0f), axiom::color_purple, vec4(0, 112, 16, 16), 
            [&render_system](axiom::button_widget& self) {
                static bool update = true;
                static bool psym = false;

                auto* physics = &axiom::ecs.get_system<axiom::physics_system3d>();
                auto& parent_widget = ui_system.widgets[self.parent];

                if(self.pressed || render_system.ctx->pressed_buttons.contains(axiom::input_code::KEY_F5)) {
                    physics->sim_active = !physics->sim_active;
                    update = true;
                }

                if(update) {
                    update = false;

                    if(physics->sim_active) {
                        auto prev_children = parent_widget->container()->container()->children;
                        parent_widget->container()->children = {self.self};
                        for(ulong child : prev_children) {
                            if(find(parent_widget->container()->children.begin(), parent_widget->container()->children.end(), child) == parent_widget->container()->children.end()) {
                                ui_system.widgets.erase(child);
                            }
                        }

                        self.icon = vec4(0, 112, 16, 16);
                    } else {
                        ui_system.input_set(self.parent);
                        ui_system.buffer(vec4(6.0f));

                        //
                        
                        ulong continue_button = axiom::button_widget::insert(vec2(32.0f), axiom::color_purple, vec4(48, 112, 16, 16), 
                            [physics](axiom::button_widget& self) {
                                if(self.held) {
                                    physics->sim_active = true;
                                } else {
                                    physics->sim_active = false;
                                }
                            }
                        );

                        parent_widget->container()->children.pop_back();
                        parent_widget->container()->children.insert(parent_widget->container()->children.begin(), continue_button);
                        
                        //

                        ulong step_button = axiom::button_widget::insert(vec2(32.0f), axiom::color_purple, vec4(32, 112, 16, 16), 
                            [physics](axiom::button_widget& self) {
                                if(self.pressed) {
                                    physics->physics_loop();
                                }
                            }
                        );

                        parent_widget->container()->children.pop_back();
                        parent_widget->container()->children.insert(parent_widget->container()->children.begin(), step_button);
                        
                        self.icon = vec4(16, 112, 16, 16);
                    }
                }
            }
        );

        ui_system.input_step();

        axiom::row_widget::insert();
        
        axiom::button_widget::insert(vec2(32.0f), axiom::color_green * 0.5f, vec4(32, 80, 16, 16), 
            [](axiom::button_widget& self) {
                if(self.pressed) {
                    debug_mode = !debug_mode;
                    if(debug_mode) self.color = axiom::color_green;
                    else self.color = axiom::color_green * 0.5f;
                }
            }
        );

        axiom::button_widget::insert(vec2(32.0f), axiom::color_red, vec4(48, 64, 16, 16), 
            [](axiom::button_widget& self) {
                if(self.pressed) {
                    do_render_grid = !do_render_grid;
                    if(do_render_grid) self.color = axiom::color_red;
                    else self.color = axiom::color_red * 0.5f;
                }
            }
        );

        ui_system.input_step(4);

        //

        ui_system.input_attach(1);
        ui_system.buffer(vec4(4.0f));
        ui_system.position(axiom::position_mode::CENTER_LEFT);
        axiom::row_widget::insert();
        axiom::button_widget::insert(vec2(40, 16), axiom::color_rose, "File", 
            [&](axiom::button_widget& w) {
                if(w.pressed) {
                    static axiom::menu_node node = {
                        .children = {
                            {
                                "Lipsum", 
                                {},
                                [&]() {
                                    ivec2 size = uvec2(500, 200);
                                    ivec2 pos = (render_system.ctx->size - size) / 2;

                                    std::string lipsum = 
                                    "Whereas recognition of the inherent dignity and of the equal and inalienable rights of all members of the human family is the foundation of freedom, justice and peace in the world"
                                    "\n\nÞar sem viðurkenning á meðfæddri reisn og jöfnum og óafsalanlegum réttindum allra manna er undirstaða frelsis, réttlætis og friðar í heiminum"
                                    "\n\nVzhledem k tomu, že uznání přirozené důstojnosti a rovných a nezadatelných práv všech členů lidské rodiny je základem svobody, spravedlnosti a míru ve světě"
                                    "\n\nПоскольку признание присущего всем членам человеческой семьи достоинства, а также равных и неотъемлемых прав является основой свободы, справедливости и всеобщего мира"
                                    "\n\nΔεδομένου ότι η αναγνώριση της εγγενούς αξιοπρέπειας και των ίσων και αναπαλλοτρίωτων δικαιωμάτων όλων των μελών της ανθρώπινης οικογένειας αποτελεί το θεμέλιο της ελευθερίας, της δικαιοσύνης και της ειρήνης στον κόσμο"
                                    "\n\nՔանի որ մարդկային ընտանիքի բոլոր անդամներին բնորոշ արժանապատվության, ինչպես նաև նրանց հավասար և անօտարելի իրավունքների ճանաչումը աշխարհում ազատության, արդարության և խաղաղության հիմքն է"
                                    "\n\nვინაიდან ადამიანთა ოჯახის ყველა წევრის თანდაყოლილი ღირსებისა და მათი თანასწორი და განუყოფელი უფლებების აღიარება თავისუფლების, სამართლიანობისა და მშვიდობის საფუძველია მსოფლიოში"
                                    ;
                                    
                                    ui_system.input_reset();
                                    ui_system.position(axiom::position_mode::TOP_LEFT);
                                    axiom::window_widget::insert("Axiom", size, pos, axiom::color_rose);
                                    axiom::panel_widget::insert();
                                    axiom::scroll_widget::insert(6.0f, true);
                                    ui_system.buffer(vec4(6.0f));
                                    axiom::column_widget::insert();

                                    axiom::text_widget::insert(lipsum, axiom::text_alignment::LEFT);
                                }
                            },
                            {
                                "Visualizer", 
                                {},
                                [rtv, visualizer_callback, &render_system, &visualizer_target]() {
                                    ivec2 size = uvec2(500, 500);
                                    ivec2 pos = (render_system.ctx->size - size) / 2;

                                    ui_system.input_reset();
                                    ui_system.position(axiom::position_mode::TOP_LEFT);
                                    axiom::window_widget::insert("Visualizer", size, pos, axiom::color_rose);

                                    //

                                    auto widget_callback = [](axiom::render_widget *self) {
                                        static vec2 cursor_pos = vec2(0.0f);
                                        static bool capture = false;
                                        static uint constraint = 0xFFFFFFFF;
                                        
                                        axiom::ui_system& ui_system = axiom::ecs.get_system<axiom::ui_system>();
                                        axiom::render_system& render_system = axiom::ecs.get_system<axiom::render_system>();
                                        
                                        uint camera = camera_entity_2d;

                                        axiom::transform2d& camera_transform = axiom::ecs.get_component<axiom::transform2d>(camera);
                                        axiom::camera2d& camera_cam = axiom::ecs.get_component<axiom::camera2d>(camera);
                                        
                                        cursor_pos = render_system.ctx->cursor_pos;
                                        cursor_pos = (cursor_pos - (vec2)self->position - (0.5f * (vec2)self->size)) / (0.5f * (vec2)self->size);
                                        
                                        mat4 view = axiom::get_view(camera_cam, camera_transform);
                                        mat4 proj = axiom::get_proj(camera_cam);

                                        mat4 inv_view = glm::inverse(view);
                                        mat4 inv_proj = glm::inverse(proj);

                                        cursor_pos = inv_view * inv_proj * vec4(cursor_pos, 0.0f, 1.0f);
                                        
                                        //std::cout << ui_system.text_cursor << "\n";
                                        if(constraint != 0xFFFFFFFF || ui_system.text_cursor) capture = false;
                                        if(ui_system.click_capture == self->self) {
                                            if(render_system.ctx->pressed_buttons.contains(axiom::input_code::MOUSE_LEFT) && !ui_system.text_cursor) {
                                                capture = true;
                                            }

                                            //

                                            if(capture) {
                                                vec2 delta = render_system.ctx->cursor_delta / (0.5f * (vec2)self->size);

                                                vec2 world_delta = mat4(mat3(inv_view)) * inv_proj * vec4(delta, 0.0f, 1.0f);

                                                camera_transform.position -= world_delta;
                                            }
                                        }

                                        if(ui_system.hover_capture == self->self) {
                                            float zoom_delta = glm::pow(1.25f, render_system.ctx->scroll_delta);
                                            if(zoom_delta != 1.0f) {
                                                vec2 offset = camera_transform.position - cursor_pos;
                                                offset /= zoom_delta;

                                                camera_transform.position = offset + cursor_pos;
                                                
                                                camera_cam.zoom *= zoom_delta;
                                            }
                                        }
                                    };

                                    axiom::render_widget::insert(visualizer_target, 0, widget_callback);
                                        
                                    axiom::column_widget::insert();
                                    axiom::text_widget::insert("", axiom::text_alignment::LEFT, false, 
                                        [](std::string current) -> std::string {
                                            static auto& rsystem = axiom::ecs.get_system<axiom::render_system>();

                                            static uint num_steps = 0;
                                            if(rsystem.ctx->pressed_buttons.contains(axiom::input_code::KEY_O)) --num_steps;
                                            if(rsystem.ctx->pressed_buttons.contains(axiom::input_code::KEY_P)) ++num_steps;

                                            tableau = axiom::solve(num_steps, 800, vec2(-100, 500), vec2(-100, 500));
                                            tableau2 = axiom::solve(0, 800, vec2(-100, 500), vec2(-100, 500));

                                            std::string str;

                                            if(tableau.size() == 70) {
                                                for(uint i = 0; i < tableau.size(); ++i) {
                                                    str += axiom::to_base(tableau[i], 10, 3);
                                                    str += " ";
                                                    if(i % 10 == 9) str += "\n";
                                                    
                                                    num_equations = 7;
                                                    num_variables = 10;
                                                }
                                            } else if(tableau.size() == 48) {
                                                for(uint i = 0; i < tableau.size(); ++i) {
                                                    str += axiom::to_base(tableau[i], 10, 3);
                                                    str += " ";
                                                    if(i % 8 == 7) str += "\n";

                                                    num_equations = 6;
                                                    num_variables = 8;
                                                }
                                            }

                                            return str;
                                        }    
                                    );
                                    
                                    //axiom::render_widget::insert(rtv, 0, visualizer_callback);
                                }
                            }
                        }
                    };

                    ui_system.input_reset();
                    ui_system.position(axiom::position_mode::TOP_LEFT);
                    axiom::menu_widget::insert(w.position, 0.5f, axiom::color_rose * 0.9f, 160, 20, 80, &node, {});
                }
            }
        );
        axiom::button_widget::insert(vec2(40, 16), axiom::color_rose, "Edit");
        axiom::button_widget::insert(vec2(50, 16), axiom::color_rose, "Debug");
        axiom::button_widget::insert(vec2(100, 16), axiom::color_rose, "Super Secret");
        ui_system.position(axiom::position_mode::TOP_LEFT);
        ui_system.buffer(vec4(0.0f));
    }

    {
        
    }

    //

    auto main_target_callback = [](axiom::render_target& target) {
        static axiom::vertices vertices = []() {
            axiom::vertices vertices;
            vertices.init();

            return std::move(vertices);
        }();

        axiom::ui_system& ui_system = axiom::ecs.get_system<axiom::ui_system>();
        axiom::render_system& render_system = axiom::ecs.get_system<axiom::render_system>();

        if(target.framebuffer.size != render_system.ctx->size) target.framebuffer.resize(render_system.ctx->size);

        static axiom::storage_buffer storage_buffer;
        if (!storage_buffer.initialized)
            storage_buffer.init();

        struct cspace {
            axiom::clip_space space;
            float padding[2];
        };
        static_assert(sizeof(cspace) == 32);

        std::vector<cspace> spaces;
        for(auto& cs : ui_system.clip_spaces) {
            spaces.push_back({cs});
        }
        storage_buffer.buffer_data(spaces.data(), spaces.size() * sizeof(cspace), axiom::usage_type::STREAM_DRAW);

        //

        vertices.vertex_buffer_data(ui_system.vertices.data(), ui_system.vertices.size(), sizeof(axiom::ui_vertex), axiom::usage_type::STREAM_DRAW);

        vertices.add_vertex_attribute(0, 3, axiom::var_type::FLOAT, false, sizeof(axiom::ui_vertex), 0);
        vertices.add_vertex_attribute(1, 2, axiom::var_type::FLOAT, false, sizeof(axiom::ui_vertex), sizeof(float) * 3);
        vertices.add_vertex_attribute(2, 4, axiom::var_type::FLOAT, false, sizeof(axiom::ui_vertex), sizeof(float) * 5);
        vertices.add_vertex_attribute(3, 1, axiom::var_type::UINT, false, sizeof(axiom::ui_vertex), sizeof(float) * 9);
        vertices.add_vertex_attribute(4, 1, axiom::var_type::UINT, false, sizeof(axiom::ui_vertex), sizeof(float) * 10);

        //

        mat3 view_matrix = glm::translate(glm::identity<mat3>(), vec2(-1.0f, -1.0f)) * glm::scale(glm::identity<mat3>(), vec2(2.0f / render_system.ctx->size.x, 2.0f / render_system.ctx->size.y));
        mat3 trans_matrix = glm::identity<mat3>();

        axiom::get_shader("ui").use();

        ui_system.font_handler.texture.bind(0);
        axiom::get_texture("ui").bind(1);
        for(int i = 0; i < ui_system.target_textures.size(); ++i) {
            ui_system.target_textures[i]->bind(i + 2);
        }

        storage_buffer.bind(0);

        axiom::push_uniform(0, &view_matrix);
        axiom::push_uniform(1, &trans_matrix);

        vertices.draw_vertices_triangles();

        //

        target.framebuffer.textures[1].bind(0);
        target.framebuffer.textures[2].bind(1);

        axiom::get_shader("ui_composite").use();
        axiom::draw_triangles(0, 6);
    };

    format = {axiom::texture_format::RGBA8, axiom::texture_format::RGBA8, axiom::texture_format::RGBA8, axiom::texture_format::DEPTHF};
    attachment = {axiom::texture_attachment::COLOR0, axiom::texture_attachment::COLOR1, axiom::texture_attachment::COLOR2, axiom::texture_attachment::DEPTH};
    axiom::render_target* main_target = axiom::render_target::create(
        main_target_callback,
        ivec2(512),
        format,
        attachment, {}
    );

    while (!ctx.should_close) {
        ctx.poll_events();

        if(ctx.pressed_buttons.contains(axiom::input_code::KEY_F11)) {
            if(ctx.is_fullscreen()) {
                ctx.restore();
            } else {
                ctx.make_fullscreen();
            }
        }
        
        if(ctx.pressed_buttons.contains(axiom::input_code::KEY_F6)) {
            render_system.take_screenshot("output/screenshot" + axiom::to_base(int64_t(axiom::get_timestamp()), 10) + ".png");
        }

        for(uint e : axiom::ecs.get_system<axiom::physics_system3d>().collectors[0].entities) {
            axiom::collider3d& collider = axiom::ecs.get_component<axiom::collider3d>(e);

            //std::cout << glm::length(collider.iit_rot * collider.angular_momentum) << " ";
        }

        //
        
        axiom::enable_blend();
        axiom::enable_depth_test();

        axiom::set_depth_func(axiom::depth_func::GREATER_EQUAL); //glDepthFunc(GL_GEQUAL);
        axiom::set_clear_depth(0.0f); //glClearDepth(0.0f);
        axiom::set_depth_range(0.0f, 1.0f); //glDepthRange(0, 1);
        //set_clip_control(); //glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);

        axiom::enable_depth_clamp();
        axiom::set_blend_func_separate(axiom::blend_func::SRC_ALPHA, axiom::blend_func::ONE_MINUS_SRC_ALPHA, axiom::blend_func::SRC_ALPHA, axiom::blend_func::ONE);

        //
        
        axiom::ecs.frame();
        
        axiom::blit(ivec4(0, 0, main_target->framebuffer.size), ivec4(0, 0, ctx.size), &main_target->framebuffer, nullptr, axiom::texture_attachment::COLOR0, axiom::texture_attachment::COLOR0, true, false, false);
        ctx.swap_buffers();
    }
}

//