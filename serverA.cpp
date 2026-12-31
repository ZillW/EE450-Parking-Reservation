#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <cstring>
#include <cstdlib>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <algorithm>
#include <cctype>

using namespace std;

#define HOST_ADDR "127.0.0.1"
#define PORT_OFFSET 100
#define UDP_PORT (21000 + PORT_OFFSET)
#define BUFFER_SIZE 4096
#define DATA_SOURCE "members.txt"

unordered_map<string, string> credentials;

string to_lowercase(const string& input) {
    string output = input;
    transform(output.begin(), output.end(), output.begin(),
              [](unsigned char c){ return tolower(c); });
    return output;
}

string transform_pwd(const string& input) {
    string output = "";
    for (char c : input) {
        if (c >= '0' && c <= '9') {
            int digit = c - '0';
            digit = (digit + 3) % 10;
            output += to_string(digit);
        } else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            char base = (c >= 'a') ? 'a' : 'A';
            int letter = c - base;
            letter = (letter + 3) % 26;
            output += (char)(base + letter);
        } else {
            output += c;
        }
    }
    return output;
}

void init_records() {
    ifstream fs(DATA_SOURCE);
    if (!fs) return;

    string id_str, u_name, p_word;
    while (fs >> id_str >> u_name >> p_word) {
        credentials[to_lowercase(u_name)] = p_word;
    }
    fs.close();
}

int main() {
    init_records();

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(HOST_ADDR);
    server_addr.sin_port = htons(UDP_PORT);

    if (bind(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        close(sock);
        exit(EXIT_FAILURE);
    }

    cout << "[Server A] Booting up using UDP on port " << UDP_PORT << "." << endl;

    char buffer[BUFFER_SIZE];
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);

    while (true) {
        memset(buffer, 0, BUFFER_SIZE);
        int len = recvfrom(sock, buffer, BUFFER_SIZE - 1, 0, (struct sockaddr*)&client_addr, &client_len);
        if (len < 0) continue;

        buffer[len] = '\0';
        stringstream ss(buffer);
        string type, user, pass;
        ss >> type;

        if (type == "AUTH") {
            ss >> user >> pass;
            
            cout << "[Server A] Received username " << user << " and password ******" << endl;

            string reply_msg;
            bool is_valid = false;
            
            string normalized_user = to_lowercase(user);
            bool is_guest = (normalized_user == "guest");

            if (is_guest) {
                const char* guest_password = std::getenv("PARKING_GUEST_PASSWORD");
                if (guest_password && *guest_password && pass == guest_password) {
                    is_valid = true;
                    cout << "[Server A] Guest has been authenticated." << endl;
                    reply_msg = "SUCCESS Guest";
                }
            } else {
                string cipher = transform_pwd(pass);
                if (credentials.count(normalized_user) && credentials[normalized_user] == cipher) {
                    is_valid = true;
                    cout << "[Server A] Member " << user << " has been authenticated." << endl;
                    reply_msg = "SUCCESS Member";
                }
            }

            if (!is_valid) {
                cout << "[Server A] The username " << user << " or password ****** is incorrect." << endl;
                reply_msg = "FAIL";
            }

            sendto(sock, reply_msg.c_str(), reply_msg.length(), 0, (struct sockaddr*)&client_addr, client_len);
        }
    }

    close(sock);
    return 0;
}