/// @file main.cpp
/// @brief Amazing: shows a distance-gradient maze, balls roll along the solved path to its darkest spot.
///        Press B to generate a new maze, Esc to quit.

#include <SFML/Graphics.hpp>

#include <box2d/box2d.h>

#include <MazeBuilder/algos.h>
#include <MazeBuilder/buildinfo.h>
#include <MazeBuilder/randomizer.h>
#include <MazeBuilder/runtime_app.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <queue>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{
    const std::string APP_NAME = "Amazing - " + std::string{mazes::buildinfo::VERSION};
    const std::filesystem::path TEMP_IMAGE_PATH{std::filesystem::temp_directory_path() / "amazing_maze_generated.png"};

    constexpr int MAX_CELLS{40};
    constexpr float FIXED_DELTA{1.0f / 120.0f};
    constexpr int SUB_STEPS{4};
    constexpr float PIXELS_PER_METER{20.0f};
    constexpr float GRAVITY_MPS2{1.0f};
    constexpr float PATH_FORCE_N{1.5f};
    constexpr float BALL_LINEAR_DAMPING{1.2f};
    constexpr unsigned int MAX_WINDOW_DIM_PX{720u};
    // Matches the 12 px cell + 2 px wall layout written by the pixels create state
    constexpr int CELL_PITCH_PX{14};
    // Pixels a ball center keeps from walls, and the extra path cost of cutting closer than that
    constexpr int BALL_MARGIN_PX{4};
    constexpr int WALL_HUG_COST{12};
    constexpr float PARALLAX_OFFSET_SCALE{5.5555512222333f};
    constexpr std::array<std::pair<int, int>, 4> DIRS{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};

    /// @brief Random maze args. The distances flag makes the written image a distance gradient
    std::string random_args(const mazes::randomizer &rng)
    {
        const auto algo = static_cast<mazes::algo>(rng.get_int(0, static_cast<int>(mazes::algo::TOTAL) - 1));
        return std::format("-r {} -c {} -s {} -a {} --distances=[0:-1] -o {}",
                           rng.get_int(5, MAX_CELLS), rng.get_int(5, MAX_CELLS),
                           rng.get_int(1, rng.get_int(2, 100'000)), mazes::to_sv_from_algo(algo),
                           TEMP_IMAGE_PATH.string());
    }

    /// @brief Runs apply() with fresh random args and loads the resulting image
    bool generate_maze(const mazes::randomizer &rng, sf::Image &image)
    {
        const auto runtime_inst = mazes::runtime_app::instance();
        if (runtime_inst == nullptr)
        {
            return false;
        }
        std::error_code ec;
        std::filesystem::remove(TEMP_IMAGE_PATH, ec);

        const auto start = std::chrono::steady_clock::now();
        (void)runtime_inst->apply(random_args(rng));
        const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
        std::printf("Apply took %.3f ms\n", elapsed.count());

        return image.loadFromFile(TEMP_IMAGE_PATH);
    }

    sf::Glsl::Vec3 to_vec3(const sf::Color &c)
    {
        return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f};
    }
} // namespace

struct dynamic_ball
{
    static constexpr std::size_t COUNT = 24u;
    static constexpr float RADIUS_M = 0.15f;

    b2BodyId body{b2_nullBodyId};
    bool hostile{false};
};

/// @brief Box2D world built from the maze image, stepped with a fixed delta so results repeat exactly
class ball_world
{
public:
    ball_world(const sf::Image &image, const mazes::randomizer &rng)
        : w{static_cast<int>(image.getSize().x)}, h{static_cast<int>(image.getSize().y)}, wall_color{image.getPixel({0u, 0u})}
    {
        wall.resize(static_cast<std::size_t>(w) * h);
        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                wall[idx(x, y)] = image.getPixel({static_cast<unsigned>(x), static_cast<unsigned>(y)}) == wall_color;
            }
        }

        b2WorldDef world_def = b2DefaultWorldDef();
        world_def.gravity = b2Vec2{0.0f, GRAVITY_MPS2};
        world_def.workerCount = 1;
        world = b2CreateWorld(&world_def);

        build_walls();
        solve_maze(image);
        spawn_balls(rng);
    }

    ~ball_world() { b2DestroyWorld(world); }

    ball_world(const ball_world &) = delete;
    ball_world &operator=(const ball_world &) = delete;

    void step()
    {
        for (const auto &ball : balls)
        {
            const b2Vec2 pos = b2Body_GetPosition(ball.body);
            const auto [dx, dy] = downhill(static_cast<int>(pos.x * PIXELS_PER_METER), static_cast<int>(pos.y * PIXELS_PER_METER));
            b2Body_ApplyForceToCenter(ball.body, b2Vec2{dx * PATH_FORCE_N, dy * PATH_FORCE_N}, true);
        }
        b2World_Step(world, FIXED_DELTA, SUB_STEPS);
    }

    [[nodiscard]] const std::vector<dynamic_ball> &get_balls() const noexcept { return balls; }
    [[nodiscard]] sf::Color get_wall_color() const noexcept { return wall_color; }
    [[nodiscard]] sf::Vector2f get_goal_px() const noexcept { return goal_px; }
    [[nodiscard]] sf::Vector2f get_size_m() const noexcept { return {w / PIXELS_PER_METER, h / PIXELS_PER_METER}; }

private:
    [[nodiscard]] std::size_t idx(const int x, const int y) const { return static_cast<std::size_t>(y) * w + x; }

    [[nodiscard]] bool is_wall(const int x, const int y) const
    {
        return x < 0 || y < 0 || x >= w || y >= h || wall[idx(x, y)];
    }

    /// @brief True when a wall is within the ball margin, so a ball centered here would touch it
    [[nodiscard]] bool near_wall(const int x, const int y) const
    {
        for (int dy = -BALL_MARGIN_PX; dy <= BALL_MARGIN_PX; dy += BALL_MARGIN_PX)
        {
            for (int dx = -BALL_MARGIN_PX; dx <= BALL_MARGIN_PX; dx += BALL_MARGIN_PX)
            {
                if (is_wall(x + dx, y + dy))
                {
                    return true;
                }
            }
        }
        return false;
    }

    /// @brief Unit step to the neighboring floor pixel closest to the goal, or zero at the goal or inside a wall
    [[nodiscard]] std::pair<int, int> downhill(const int x, const int y) const
    {
        std::pair<int, int> best_dir{0, 0};
        if (is_wall(x, y))
        {
            return best_dir;
        }
        int best = path_dist[idx(x, y)];
        for (const auto &[dx, dy] : DIRS)
        {
            if (!is_wall(x + dx, y + dy) && path_dist[idx(x + dx, y + dy)] >= 0 && path_dist[idx(x + dx, y + dy)] < best)
            {
                best = path_dist[idx(x + dx, y + dy)];
                best_dir = {dx, dy};
            }
        }
        return best_dir;
    }

    /// @brief Shortest-path flood from the darkest floor pixels (the gradient's goal) through every floor pixel,
    ///        giving the true path cost to the goal, which plain gradient descent can't see around dead ends.
    ///        Pixels hugging a wall cost extra, so the path keeps balls clear of corners they would snag on
    void solve_maze(const sf::Image &image)
    {
        const auto luminance = [&](const int i)
        {
            const sf::Color c = image.getPixel({static_cast<unsigned>(i % w), static_cast<unsigned>(i / w)});
            return (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.0f;
        };
        const int total = w * h;
        float darkest = 2.0f;
        for (int i = 0; i < total; ++i)
        {
            if (!wall[i])
            {
                darkest = std::min(darkest, luminance(i));
            }
        }

        path_dist.assign(total, -1);
        using node = std::pair<int, int>; // path cost, pixel index
        std::priority_queue<node, std::vector<node>, std::greater<>> queue;
        sf::Vector2f goal_sum{0.0f, 0.0f};
        int goal_count = 0;
        for (int i = 0; i < total; ++i)
        {
            if (!wall[i] && luminance(i) <= darkest + 0.004f)
            {
                path_dist[i] = 0;
                queue.push({0, i});
                goal_sum += sf::Vector2f{static_cast<float>(i % w), static_cast<float>(i / w)};
                ++goal_count;
            }
        }
        goal_px = goal_sum / static_cast<float>(std::max(goal_count, 1));

        while (!queue.empty())
        {
            const auto [cost, i] = queue.top();
            queue.pop();
            if (cost > path_dist[i])
            {
                continue;
            }
            for (const auto &[dx, dy] : DIRS)
            {
                const int nx = i % w + dx;
                const int ny = i / w + dy;
                if (is_wall(nx, ny))
                {
                    continue;
                }
                const int next_cost = cost + (near_wall(nx, ny) ? WALL_HUG_COST : 1);
                if (path_dist[idx(nx, ny)] < 0 || next_cost < path_dist[idx(nx, ny)])
                {
                    path_dist[idx(nx, ny)] = next_cost;
                    queue.push({next_cost, static_cast<int>(idx(nx, ny))});
                }
            }
        }
    }

    /// @brief Random position, in meters, whose whole ball footprint is clear of walls
    [[nodiscard]] b2Vec2 pick_floor_position(const mazes::randomizer &rng) const
    {
        for (;;)
        {
            const int x = rng.get_int(0, w - 1);
            const int y = rng.get_int(0, h - 1);
            if (!near_wall(x, y))
            {
                return b2Vec2{(x + 0.5f) / PIXELS_PER_METER, (y + 0.5f) / PIXELS_PER_METER};
            }
        }
    }

    void spawn_balls(const mazes::randomizer &rng)
    {
        balls.resize(dynamic_ball::COUNT);
        b2ShapeDef shape_def = b2DefaultShapeDef();
        shape_def.density = 1.0f;
        shape_def.material.friction = 0.2f;
        shape_def.material.restitution = 0.8f;
        const b2Circle circle{b2Vec2{0.0f, 0.0f}, dynamic_ball::RADIUS_M};

        for (std::size_t i = 0; i < balls.size(); ++i)
        {
            const auto velocity = rng.sample_float_n(-1.0f, 1.0f, 2);
            b2BodyDef body_def = b2DefaultBodyDef();
            body_def.type = b2_dynamicBody;
            body_def.linearDamping = BALL_LINEAR_DAMPING;
            body_def.position = pick_floor_position(rng);
            body_def.linearVelocity = b2Vec2{velocity[0], velocity[1]};
            balls[i].body = b2CreateBody(world, &body_def);
            balls[i].hostile = i % 3u == 0u;
            b2CreateCircleShape(balls[i].body, &shape_def, &circle);
        }
    }

    /// @brief Static boxes covering every wall pixel, so physics matches the drawn image exactly.
    ///        Horizontal runs are merged into one box, then identical runs on adjacent rows are stacked
    void build_walls()
    {
        const b2BodyDef body_def = b2DefaultBodyDef();
        const b2BodyId walls = b2CreateBody(world, &body_def);
        const b2ShapeDef shape_def = b2DefaultShapeDef();

        using run_key = std::pair<int, int>; // x range of a run, mapped to the row it started on
        std::map<run_key, int> open;
        for (int y = 0; y <= h; ++y) // row h is empty and flushes the last runs
        {
            std::map<run_key, int> next;
            for (int x = 0; x < w && y < h;)
            {
                if (!is_wall(x, y))
                {
                    ++x;
                    continue;
                }
                const int start = x;
                while (x < w && is_wall(x, y))
                {
                    ++x;
                }
                const auto match = open.extract({start, x});
                next[{start, x}] = match ? match.mapped() : y;
            }
            for (const auto &[run, y0] : open)
            {
                const b2Vec2 half{(run.second - run.first) * 0.5f / PIXELS_PER_METER, (y - y0) * 0.5f / PIXELS_PER_METER};
                const b2Vec2 center{(run.first + run.second) * 0.5f / PIXELS_PER_METER, (y0 + y) * 0.5f / PIXELS_PER_METER};
                const b2Polygon box = b2MakeOffsetBox(half.x, half.y, center, b2MakeRot(0.0f));
                b2CreatePolygonShape(walls, &shape_def, &box);
            }
            open = std::move(next);
        }
    }

    int w, h;
    sf::Color wall_color;
    std::vector<char> wall;
    std::vector<int> path_dist;
    sf::Vector2f goal_px;
    b2WorldId world{b2_nullWorldId};
    std::vector<dynamic_ball> balls;
};

int main(int, char *argv[])
{
    try
    {
        const mazes::randomizer rng;
        const std::filesystem::path resource_dir = std::filesystem::absolute(argv[0]).parent_path() / "resources";

        sf::RenderWindow window{sf::VideoMode{{MAX_WINDOW_DIM_PX, MAX_WINDOW_DIM_PX}, 32}, APP_NAME};
        window.setFramerateLimit(120u);
        if (sf::Image icon; icon.loadFromFile(resource_dir / "icon.bmp"))
        {
            window.setIcon(icon);
        }

        // Both shaders are optional, without them the maze is drawn plain
        sf::Shader parallax_shader, cutout_shader;
        const bool fx = sf::Shader::isAvailable() &&
                        parallax_shader.loadFromFile(resource_dir / "parallax.frag", sf::Shader::Type::Fragment) &&
                        cutout_shader.loadFromFile(resource_dir / "cutout.frag", sf::Shader::Type::Fragment);
        if (!fx)
        {
            std::fprintf(stderr, "Parallax shaders unavailable, drawing the maze without them\n");
        }

        sf::Image image;
        sf::Texture texture;
        sf::Sprite sprite{texture};
        std::unique_ptr<ball_world> physics;
        float pixels_per_meter{PIXELS_PER_METER};
        sf::CircleShape ball_shape;
        ball_shape.setOutlineThickness(1.0f);
        ball_shape.setOutlineColor(sf::Color::Black);

        // Generates a maze, then rebuilds everything that depends on it
        const auto load_maze = [&]()
        {
            if (!generate_maze(rng, image) || !texture.loadFromImage(image))
            {
                return false;
            }
            physics = std::make_unique<ball_world>(image, rng);
            sprite.setTexture(texture, true);

            // Integer upscale so every maze pixel stays crisp
            const sf::Vector2f size{image.getSize()};
            const float scale = std::max(1.0f, std::floor(MAX_WINDOW_DIM_PX / std::max(size.x, size.y)));
            sprite.setScale({scale, scale});
            window.setSize(sf::Vector2u{size * scale});
            window.setView(sf::View{sf::FloatRect{{0.0f, 0.0f}, size * scale}});
            pixels_per_meter = PIXELS_PER_METER * scale;
            ball_shape.setRadius(dynamic_ball::RADIUS_M * pixels_per_meter);
            ball_shape.setOrigin({ball_shape.getRadius(), ball_shape.getRadius()});

            if (fx)
            {
                const sf::FloatRect bounds = sprite.getGlobalBounds();
                const auto wall_color = to_vec3(physics->get_wall_color());
                parallax_shader.setUniform("wallColor", wall_color);
                parallax_shader.setUniform("maze", texture);
                parallax_shader.setUniform("iResolution", sf::Glsl::Vec2{size * scale});
                parallax_shader.setUniform("mazeRect", sf::Glsl::Vec4{bounds.position.x, bounds.position.y, bounds.size.x, bounds.size.y});
                parallax_shader.setUniform("cellUv", CELL_PITCH_PX / size.x);
                cutout_shader.setUniform("wallColor", wall_color);
                cutout_shader.setUniform("texSize", sf::Glsl::Vec2{size});
                cutout_shader.setUniform("goalPx", sf::Glsl::Vec2{physics->get_goal_px()});
                cutout_shader.setUniform("cell", static_cast<float>(CELL_PITCH_PX));
            }
            return true;
        };
        if (!load_maze())
        {
            throw std::runtime_error("failed to generate a maze image at " + TEMP_IMAGE_PATH.string());
        }

        std::printf("%s\n", "Press B to generate a new maze");

        sf::Clock frame_clock;
        const sf::Clock total_clock;
        float accumulator{0.0f};
        std::vector<sf::Glsl::Vec3> ball_glow(dynamic_ball::COUNT);
        while (window.isOpen())
        {
            while (const auto event = window.pollEvent())
            {
                if (event->is<sf::Event::Closed>())
                {
                    window.close();
                }
                else if (const auto *key = event->getIf<sf::Event::KeyPressed>())
                {
                    if (key->code == sf::Keyboard::Key::Escape)
                    {
                        window.close();
                    }
                    else if (key->code == sf::Keyboard::Key::B)
                    {
                        load_maze();
                    }
                }
            }

            accumulator = std::min(accumulator + frame_clock.restart().asSeconds(), 0.25f);
            for (; accumulator >= FIXED_DELTA; accumulator -= FIXED_DELTA)
            {
                physics->step();
            }

            // Each ball's screen position, also used by the shader glow and the parallax offset
            float mean_x_m{0.0f};
            for (std::size_t i = 0; i < ball_glow.size(); ++i)
            {
                const b2Vec2 pos = b2Body_GetPosition(physics->get_balls()[i].body);
                ball_glow[i] = {pos.x * pixels_per_meter, pos.y * pixels_per_meter, physics->get_balls()[i].hostile ? 1.0f : 0.0f};
                mean_x_m += pos.x / static_cast<float>(ball_glow.size());
            }

            window.clear(sf::Color::Black);
            if (fx)
            {
                const float seconds = total_clock.getElapsedTime().asSeconds();
                parallax_shader.setUniform("iTime", seconds / 10.0f);
                parallax_shader.setUniform("iOffset", (mean_x_m / physics->get_size_m().x - 0.5f) * PARALLAX_OFFSET_SCALE);
                parallax_shader.setUniformArray("balls", ball_glow.data(), ball_glow.size());
                cutout_shader.setUniform("time", seconds);

                window.draw(sf::RectangleShape{window.getView().getSize()}, &parallax_shader);
                window.draw(sprite, &cutout_shader);
            }
            else
            {
                window.draw(sprite);
            }
            for (std::size_t i = 0; i < ball_glow.size(); ++i)
            {
                ball_shape.setPosition({ball_glow[i].x, ball_glow[i].y});
                ball_shape.setFillColor(ball_glow[i].z > 0.5f ? sf::Color{230, 70, 70} : sf::Color{80, 220, 90});
                window.draw(ball_shape);
            }
            window.display();
        }
    }
    catch (const std::exception &ex)
    {
        std::fprintf(stderr, "Unhandled exception: %s\n", ex.what());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
