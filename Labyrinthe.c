#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define PORT 8080
#define BACKLOG 16
#define RECV_BUF_SIZE 8192

enum {
    WALL_TOP    = 1 << 0,
    WALL_RIGHT  = 1 << 1,
    WALL_BOTTOM = 1 << 2,
    WALL_LEFT   = 1 << 3
};

typedef struct {
    int w;
    int h;
    int *walls;
} Maze;

typedef struct {
    int x;
    int y;
} Point;

static int clamp_int(int val, int min_v, int max_v) {
    if (val < min_v) return min_v;
    if (val > max_v) return max_v;
    return val;
}

static Maze *maze_create(int w, int h) {
    Maze *m = malloc(sizeof(Maze));
    if (!m) return NULL;
    m->w = w;
    m->h = h;
    m->walls = malloc((size_t)(w * h) * sizeof(int));
    if (!m->walls) {
        free(m);
        return NULL;
    }
    for (int i = 0; i < w * h; ++i) {
        m->walls[i] = WALL_TOP | WALL_RIGHT | WALL_BOTTOM | WALL_LEFT;
    }
    return m;
}

static void maze_destroy(Maze *m) {
    if (!m) return;
    free(m->walls);
    free(m);
}

static void maze_generate_dfs(Maze *m) {
    int total = m->w * m->h;
    int *visited = calloc((size_t)total, sizeof(int));
    Point *stack = malloc((size_t)total * sizeof(Point));
    if (!visited || !stack) {
        free(visited);
        free(stack);
        return;
    }

    int sp = 0;
    visited[0] = 1;
    stack[sp++] = (Point){0, 0};

    const int dx[4] = {0, 1, 0, -1};
    const int dy[4] = {-1, 0, 1, 0};
    const int dir_wall[4] = {WALL_TOP, WALL_RIGHT, WALL_BOTTOM, WALL_LEFT};
    const int opp_wall[4] = {WALL_BOTTOM, WALL_LEFT, WALL_TOP, WALL_RIGHT};

    while (sp > 0) {
        Point cur = stack[sp - 1];
        int neighbors[4];
        int n_count = 0;

        for (int d = 0; d < 4; ++d) {
            int nx = cur.x + dx[d];
            int ny = cur.y + dy[d];
            if (nx >= 0 && nx < m->w && ny >= 0 && ny < m->h) {
                if (!visited[ny * m->w + nx]) {
                    neighbors[n_count++] = d;
                }
            }
        }

        if (n_count > 0) {
            int chosen_dir = neighbors[rand() % n_count];
            int nx = cur.x + dx[chosen_dir];
            int ny = cur.y + dy[chosen_dir];
            int cur_idx = cur.y * m->w + cur.x;
            int nxt_idx = ny * m->w + nx;

            m->walls[cur_idx] &= ~dir_wall[chosen_dir];
            m->walls[nxt_idx] &= ~opp_wall[chosen_dir];

            visited[nxt_idx] = 1;
            stack[sp++] = (Point){nx, ny};
        } else {
            sp--;
        }
    }

    free(visited);
    free(stack);
}

static int can_move(const Maze *m, int x, int y, int dir) {
    int w = m->w;
    int mask = m->walls[y * w + x];
    if (dir == 0 && (mask & WALL_TOP) == 0 && y > 0) return 1;
    if (dir == 1 && (mask & WALL_RIGHT) == 0 && x + 1 < w) return 1;
    if (dir == 2 && (mask & WALL_BOTTOM) == 0 && y + 1 < m->h) return 1;
    if (dir == 3 && (mask & WALL_LEFT) == 0 && x > 0) return 1;
    return 0;
}

static Point *maze_shortest_path(const Maze *m, int *out_len) {
    *out_len = 0;
    int total = m->w * m->h;
    int *parent = malloc((size_t)total * sizeof(int));
    Point *queue = malloc((size_t)total * sizeof(Point));
    if (!parent || !queue) {
        free(parent);
        free(queue);
        return NULL;
    }

    for (int i = 0; i < total; ++i) parent[i] = -1;

    int head = 0;
    int tail = 0;
    parent[0] = 0;
    queue[tail++] = (Point){0, 0};

    const int dx[4] = {0, 1, 0, -1};
    const int dy[4] = {-1, 0, 1, 0};

    int found = 0;
    while (head < tail) {
        Point cur = queue[head++];
        if (cur.x == m->w - 1 && cur.y == m->h - 1) {
            found = 1;
            break;
        }
        for (int d = 0; d < 4; ++d) {
            if (!can_move(m, cur.x, cur.y, d)) continue;
            int nx = cur.x + dx[d];
            int ny = cur.y + dy[d];
            int nxt_idx = ny * m->w + nx;
            if (parent[nxt_idx] == -1) {
                parent[nxt_idx] = cur.y * m->w + cur.x;
                queue[tail++] = (Point){nx, ny};
            }
        }
    }

    if (!found) {
        free(parent);
        free(queue);
        return NULL;
    }

    Point *rev = malloc((size_t)total * sizeof(Point));
    if (!rev) {
        free(parent);
        free(queue);
        return NULL;
    }

    int count = 0;
    int cur_idx = (m->h - 1) * m->w + (m->w - 1);
    while (1) {
        rev[count++] = (Point){cur_idx % m->w, cur_idx / m->w};
        if (cur_idx == 0) break;
        cur_idx = parent[cur_idx];
    }

    Point *path = malloc((size_t)count * sizeof(Point));
    if (path) {
        for (int i = 0; i < count; ++i) {
            path[i] = rev[count - 1 - i];
        }
        *out_len = count;
    }

    free(rev);
    free(parent);
    free(queue);
    return path;
}

static int place_gates_on_path(const Point *path, int path_len, int desired_gates, Point *out_gates) {
    if (!path || path_len <= 2 || desired_gates <= 0) return 0;

    int eligible_count = path_len - 2;
    if (desired_gates > eligible_count) {
        desired_gates = eligible_count;
    }

    int *eligible_indices = malloc((size_t)eligible_count * sizeof(int));
    if (!eligible_indices) return 0;

    for (int i = 0; i < eligible_count; ++i) {
        eligible_indices[i] = i + 1;
    }

    for (int i = eligible_count - 1; i > 0; --i) {
        int j = rand() % (i + 1);
        int tmp = eligible_indices[i];
        eligible_indices[i] = eligible_indices[j];
        eligible_indices[j] = tmp;
    }

    int *chosen = malloc((size_t)desired_gates * sizeof(int));
    if (!chosen) {
        free(eligible_indices);
        return 0;
    }
    for (int i = 0; i < desired_gates; ++i) {
        chosen[i] = eligible_indices[i];
    }
    for (int i = 0; i < desired_gates - 1; ++i) {
        for (int j = i + 1; j < desired_gates; ++j) {
            if (chosen[j] < chosen[i]) {
                int tmp = chosen[i];
                chosen[i] = chosen[j];
                chosen[j] = tmp;
            }
        }
    }

    for (int i = 0; i < desired_gates; ++i) {
        out_gates[i] = path[chosen[i]];
    }

    free(chosen);
    free(eligible_indices);
    return desired_gates;
}

static char *read_file_all(const char *filepath, size_t *out_size) {
    FILE *fp = fopen(filepath, "rb");
    if (!fp) return NULL;

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long file_len = ftell(fp);
    if (file_len < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);

    char *buf = malloc((size_t)file_len + 1);
    if (!buf) {
        fclose(fp);
        return NULL;
    }

    size_t read_bytes = fread(buf, 1, (size_t)file_len, fp);
    buf[read_bytes] = '\0';
    fclose(fp);

    if (out_size) *out_size = read_bytes;
    return buf;
}

/* Vérifie si path correspond à un fichier image local sûr dans le dossier courant */
static const char *image_mime_type(const char *path) {
    if (!path || path[0] != '/') return NULL;
    const char *name = path + 1;
    if (name[0] == '\0' || strchr(name, '/') != NULL || strstr(name, "..") != NULL) {
        return NULL;
    }
    size_t len = strlen(name);
    if (len >= 4 && strcmp(name + len - 4, ".png") == 0) return "image/png";
    if (len >= 4 && strcmp(name + len - 4, ".jpg") == 0) return "image/jpeg";
    if (len >= 5 && strcmp(name + len - 5, ".jpeg") == 0) return "image/jpeg";
    return NULL;
}

static int parse_query_int(const char *query, const char *key, int default_val) {
    if (!query || !key) return default_val;
    size_t key_len = strlen(key);
    const char *p = query;

    while (*p) {
        if (strncmp(p, key, key_len) == 0 && p[key_len] == '=') {
            const char *val_str = p + key_len + 1;
            char *endptr = NULL;
            errno = 0;
            long v = strtol(val_str, &endptr, 10);
            if (errno == 0 && endptr != val_str && (*endptr == '&' || *endptr == '\0')) {
                return (int)v;
            }
        }
        const char *amp = strchr(p, '&');
        if (!amp) break;
        p = amp + 1;
    }
    return default_val;
}

static int send_all(int fd, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, data + sent, len - sent, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

static void send_http_response(int client_fd, int status_code, const char *status_text,
                               const char *content_type, const char *body, size_t body_len,
                               int no_store) {
    char header[1024];
    int hlen = snprintf(
        header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "%s"
        "Connection: close\r\n\r\n",
        status_code, status_text, content_type, body_len,
        no_store ? "Cache-Control: no-store\r\n" : ""
    );
    if (hlen > 0) {
        send_all(client_fd, header, (size_t)hlen);
    }
    if (body && body_len > 0) {
        send_all(client_fd, body, body_len);
    }
}

static void handle_client(int client_fd) {
    char buf[RECV_BUF_SIZE];
    ssize_t received = recv(client_fd, buf, sizeof(buf) - 1, 0);
    if (received <= 0) {
        close(client_fd);
        return;
    }
    buf[received] = '\0';

    char method[16] = {0};
    char target[1024] = {0};
    if (sscanf(buf, "%15s %1023s", method, target) != 2) {
        const char *msg = "400 Bad Request";
        send_http_response(client_fd, 400, "Bad Request", "text/plain; charset=utf-8",
                           msg, strlen(msg), 1);
        close(client_fd);
        return;
    }

    if (strcmp(method, "GET") != 0) {
        const char *msg = "405 Method Not Allowed";
        send_http_response(client_fd, 405, "Method Not Allowed", "text/plain; charset=utf-8",
                           msg, strlen(msg), 1);
        close(client_fd);
        return;
    }

    char path[512] = {0};
    const char *qmark = strchr(target, '?');
    const char *query = NULL;
    if (qmark) {
        size_t plen = (size_t)(qmark - target);
        if (plen >= sizeof(path)) plen = sizeof(path) - 1;
        memcpy(path, target, plen);
        path[plen] = '\0';
        query = qmark + 1;
    } else {
        snprintf(path, sizeof(path), "%s", target);
    }

    if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        size_t html_len = 0;
        char *html = read_file_all("index.html", &html_len);
        if (!html) {
            const char *err = "<h1>500</h1><p>Impossible de lire index.html</p>";
            send_http_response(client_fd, 500, "Internal Server Error",
                               "text/html; charset=utf-8", err, strlen(err), 1);
        } else {
            send_http_response(client_fd, 200, "OK", "text/html; charset=utf-8",
                               html, html_len, 1);
            free(html);
        }
        close(client_fd);
        return;
    }

    /* Fichiers images locaux placés à côté de labyrinthe.c */
    const char *img_mime = image_mime_type(path);
    if (img_mime != NULL) {
        size_t img_len = 0;
        char *img_data = read_file_all(path + 1, &img_len);
        if (!img_data) {
            const char *err = "{\"error\":\"image_not_found\"}";
            send_http_response(client_fd, 404, "Not Found",
                               "application/json; charset=utf-8", err, strlen(err), 1);
        } else {
            send_http_response(client_fd, 200, "OK", img_mime, img_data, img_len, 1);
            free(img_data);
        }
        close(client_fd);
        return;
    }

    if (strcmp(path, "/maze") == 0) {
        int w = clamp_int(parse_query_int(query, "w", 15), 5, 45);
        int h = clamp_int(parse_query_int(query, "h", 11), 5, 35);
        int gates_req = clamp_int(parse_query_int(query, "gates", 4), 0, 20);

        Maze *m = maze_create(w, h);
        if (!m) {
            const char *err = "{\"error\":\"allocation_failed\"}";
            send_http_response(client_fd, 500, "Internal Server Error",
                               "application/json; charset=utf-8", err, strlen(err), 1);
            close(client_fd);
            return;
        }

        maze_generate_dfs(m);

        int path_len = 0;
        Point *path = maze_shortest_path(m, &path_len);
        Point *gates = malloc((size_t)(gates_req > 0 ? gates_req : 1) * sizeof(Point));
        int gates_count = 0;

        if (path && gates) {
            gates_count = place_gates_on_path(path, path_len, gates_req, gates);
        }

        size_t cap = (size_t)(w * h * 6 + gates_count * 16 + 128);
        char *json = malloc(cap);
        if (json) {
            size_t pos = 0;
            pos += (size_t)snprintf(json + pos, cap - pos, "{\"w\":%d,\"h\":%d,\"walls\":[", w, h);
            int total = w * h;
            for (int i = 0; i < total; ++i) {
                pos += (size_t)snprintf(json + pos, cap - pos, "%s%d", (i == 0 ? "" : ","), m->walls[i]);
            }
            pos += (size_t)snprintf(json + pos, cap - pos, "],\"gates\":[");
            for (int i = 0; i < gates_count; ++i) {
                pos += (size_t)snprintf(json + pos, cap - pos, "%s[%d,%d]",
                                       (i == 0 ? "" : ","), gates[i].x, gates[i].y);
            }
            pos += (size_t)snprintf(json + pos, cap - pos, "]}");

            send_http_response(client_fd, 200, "OK", "application/json; charset=utf-8",
                               json, strlen(json), 1);
            free(json);
        } else {
            const char *err = "{\"error\":\"json_alloc_failed\"}";
            send_http_response(client_fd, 500, "Internal Server Error",
                               "application/json; charset=utf-8", err, strlen(err), 1);
        }

        free(gates);
        free(path);
        maze_destroy(m);
        close(client_fd);
        return;
    }

    const char *not_found = "{\"error\":\"not_found\"}";
    send_http_response(client_fd, 404, "Not Found", "application/json; charset=utf-8",
                       not_found, strlen(not_found), 1);
    close(client_fd);
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    srand((unsigned int)time(NULL));

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(server_fd);
        return EXIT_FAILURE;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, BACKLOG) < 0) {
        perror("listen");
        close(server_fd);
        return EXIT_FAILURE;
    }

    printf("Serveur Labyrinthe-Critique en écoute sur http://localhost:%d\n", PORT);
    fflush(stdout);

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }
        handle_client(client_fd);
    }

    close(server_fd);
    return EXIT_SUCCESS;
}