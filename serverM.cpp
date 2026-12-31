#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <sys/wait.h>
#include <signal.h>

using namespace std;

#define LOCALHOST "127.0.0.1"
#define PORT_OFFSET 100

#define PORT_AUTH_SERVER (21000 + PORT_OFFSET)
#define PORT_RES_SERVER (22000 + PORT_OFFSET)
#define PORT_PRICE_SERVER (23000 + PORT_OFFSET)
#define MY_UDP_PORT (24000 + PORT_OFFSET)
#define MY_TCP_PORT (25000 + PORT_OFFSET)

#define BUF_SIZE 4096

int tcp_listener;
int udp_channel;
struct sockaddr_in auth_addr, res_addr, price_addr;

void init_backend_addresses() {
    memset(&auth_addr, 0, sizeof(auth_addr));
    auth_addr.sin_family = AF_INET;
    auth_addr.sin_port = htons(PORT_AUTH_SERVER);
    auth_addr.sin_addr.s_addr = inet_addr(LOCALHOST);

    memset(&res_addr, 0, sizeof(res_addr));
    res_addr.sin_family = AF_INET;
    res_addr.sin_port = htons(PORT_RES_SERVER);
    res_addr.sin_addr.s_addr = inet_addr(LOCALHOST);

    memset(&price_addr, 0, sizeof(price_addr));
    price_addr.sin_family = AF_INET;
    price_addr.sin_port = htons(PORT_PRICE_SERVER);
    price_addr.sin_addr.s_addr = inet_addr(LOCALHOST);
}

string communicate_with_backend(const string& message, struct sockaddr_in target_addr) {
    socklen_t addr_len = sizeof(target_addr);
    
    if (sendto(udp_channel, message.c_str(), message.length(), 0, (struct sockaddr *)&target_addr, addr_len) < 0) {
        perror("UDP send failed");
        return "";
    }

    char response_buf[BUF_SIZE];
    struct sockaddr_in incoming_addr;
    socklen_t incoming_len = sizeof(incoming_addr);
    
    int received = recvfrom(udp_channel, response_buf, BUF_SIZE - 1, 0, (struct sockaddr *)&incoming_addr, &incoming_len);
    if (received < 0) {
        perror("UDP receive failed");
        return "";
    }
    response_buf[received] = '\0';
    
    return string(response_buf);
}

void reply_to_client(int client_fd, const string& msg) {
    if (send(client_fd, msg.c_str(), msg.length(), 0) < 0) {
        perror("TCP send failed");
    }
}

void process_client_request(int client_fd) {
    char buffer[BUF_SIZE];
    string current_user = "";
    bool user_is_guest = false;

    while(true) {
        memset(buffer, 0, BUF_SIZE);
        int bytes_read = recv(client_fd, buffer, BUF_SIZE - 1, 0);
        if (bytes_read <= 0) {
            close(client_fd);
            return;
        }
        buffer[bytes_read] = '\0';
        
        stringstream input_ss(buffer);
        string action;
        input_ss >> action;

        if (action == "AUTH") {
            string u_name, p_word;
            input_ss >> u_name >> p_word;
            current_user = u_name;
            
            cout << "Server M received username " << u_name << " and password ******" << endl;

            string auth_req = "AUTH " + u_name + " " + p_word;
            cout << "Server M sent the authentication request to Server A." << endl;
            
            string result = communicate_with_backend(auth_req, auth_addr);
            
            cout << "Server M received the response from Server A using UDP over port " << MY_UDP_PORT << "." << endl;
            
            reply_to_client(client_fd, result);
            cout << "Server M sent the response to the client using TCP over port " << MY_TCP_PORT << "." << endl;
            
            if (u_name == "guest") user_is_guest = true;
        }
        else if (action == "SEARCH") {
            string target_lot;
            if (!(input_ss >> target_lot)) target_lot = "ALL";

            if (user_is_guest) {
                cout << "Server M received an availability request from Guest for " << (target_lot == "ALL" ? "all" : target_lot) 
                     << " using TCP over port " << MY_TCP_PORT << "." << endl;
            } else {
                cout << "Server M received an availability request from " << current_user << " for " << (target_lot == "ALL" ? "all" : target_lot)
                     << " using TCP over port " << MY_TCP_PORT << "." << endl;
            }

            string search_req = "SEARCH " + target_lot;
            cout << "Server M sent the availability request to Server R." << endl;
            
            string search_res = communicate_with_backend(search_req, res_addr);

            cout << "Server M received the response from Server R using UDP over port " << MY_UDP_PORT << "." << endl;

            reply_to_client(client_fd, search_res);
            cout << "Server M sent the availability information to the client." << endl;
        }
        else if (action == "RESERVE") {
            string spot_id;
            input_ss >> spot_id;
            
            vector<string> time_slots;
            string t;
            while(input_ss >> t) time_slots.push_back(t);

            cout << "Server M received a reservation request from " << current_user 
                 << " using TCP over port " << MY_TCP_PORT << "." << endl;
            
            string reserve_req = "RESERVE " + current_user + " " + spot_id;
            for(const string& slot : time_slots) reserve_req += " " + slot;

            cout << "Server M sent the reservation request to Server R." << endl;
            string res_response = communicate_with_backend(reserve_req, res_addr);

            cout << "Server M received the response from Server R using UDP over port " << MY_UDP_PORT << "." << endl;

            stringstream parser(res_response);
            string status_code;
            parser >> status_code;

            if (status_code == "PARTIAL") {
                reply_to_client(client_fd, res_response);
                cout << "Server M sent the partial reservation confirmation request to the client." << endl;

                memset(buffer, 0, BUF_SIZE);
                int read_conf = recv(client_fd, buffer, BUF_SIZE - 1, 0);
                if (read_conf <= 0) {
                    close(client_fd);
                    return;
                }
                buffer[read_conf] = '\0';
                string confirm_choice = string(buffer);

                if (confirm_choice.find("Y") != string::npos || confirm_choice.find("y") != string::npos) {
                    cout << "Server M sent the confirmation response to Server R." << endl;
                    string valid_slots; 
                    size_t sep = res_response.find("|");
                    if (sep != string::npos) {
                        valid_slots = res_response.substr(sep + 1);
                    }
                    
                    string commit_req = "RESERVE_COMMIT " + current_user + " " + spot_id + valid_slots;
                    res_response = communicate_with_backend(commit_req, res_addr);
                } else {
                    cout << "Server M sent the confirmation response to Server R." << endl;
                    communicate_with_backend("RESERVE_CANCEL " + current_user, res_addr);
                    reply_to_client(client_fd, "FAIL Cancelled");
                    continue;
                }
            }

            if (res_response.substr(0, 7) == "SUCCESS") {
                cout << "Server M sent the pricing request to Server P." << endl;
                
                stringstream parser_suc(res_response);
                string dummy, r_spot;
                parser_suc >> dummy >> r_spot; 
                string calc_req = "CALC " + current_user + " " + r_spot;
                string sl;
                while(parser_suc >> sl) calc_req += " " + sl;

                string price_res = communicate_with_backend(calc_req, price_addr);
                
               
                cout << "Server M received the pricing information from Server P using UDP over port " << MY_UDP_PORT << "." << endl;
                
                string final_msg = res_response + " " + price_res;
                reply_to_client(client_fd, final_msg);
                
                
                cout << "Server M sent the reservation result to the client." << endl;

            } else {
                reply_to_client(client_fd, res_response);
                cout << "Server M sent the reservation result to the client." << endl;
            }
        }
        else if (action == "LOOKUP") {
            cout << "Server M received a lookup request from " << current_user 
                 << " using TCP over port " << MY_TCP_PORT << "." << endl;
            
            string lookup_req = "LOOKUP " + current_user;
            cout << "Server M sent the lookup request to Server R." << endl;
            
            string lookup_res = communicate_with_backend(lookup_req, res_addr);
            cout << "Server M received the response from Server R using UDP over port " << MY_UDP_PORT << "." << endl;
            
            reply_to_client(client_fd, lookup_res);
            cout << "Server M sent the lookup result to the client." << endl;
        }
        else if (action == "CANCEL") {
            string spot_id;
            input_ss >> spot_id;
            
            string remaining_slots;
            getline(input_ss, remaining_slots);

            cout << "Server M received a cancellation request from " << current_user 
                 << " using TCP over port " << MY_TCP_PORT << "." << endl;
            
            string cancel_req = "CANCEL " + current_user + " " + spot_id + remaining_slots;
            cout << "Server M sent the cancellation request to Server R." << endl;
            
            string res_outcome = communicate_with_backend(cancel_req, res_addr);
            cout << "Server M received the response from Server R using UDP over port " << MY_UDP_PORT << "." << endl;
            
            if (res_outcome.substr(0, 7) == "SUCCESS") {
                cout << "Server M sent the refund request to Server P." << endl;
                string refund_req = "REFUND " + current_user + " " + spot_id + remaining_slots;
                
                string price_outcome = communicate_with_backend(refund_req, price_addr);
                
               
                cout << "Server M received the refund information from Server P using UDP over port " << MY_UDP_PORT << "." << endl;
                
                string final_msg = res_outcome + " " + price_outcome;
                reply_to_client(client_fd, final_msg);
            } else {
                reply_to_client(client_fd, res_outcome);
            }
        }
        else if (action == "QUIT") {
            break;
        }
    }
    close(client_fd);
}

void sigchld_handler(int s) {
    while (waitpid(-1, NULL, WNOHANG) > 0);
}

int main() {
    init_backend_addresses();

    udp_channel = socket(AF_INET, SOCK_DGRAM, 0);
    if (udp_channel < 0) {
        perror("UDP socket creation failed");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in udp_bind_addr;
    memset(&udp_bind_addr, 0, sizeof(udp_bind_addr));
    udp_bind_addr.sin_family = AF_INET;
    udp_bind_addr.sin_addr.s_addr = inet_addr(LOCALHOST);
    udp_bind_addr.sin_port = htons(MY_UDP_PORT);

    if (bind(udp_channel, (struct sockaddr *)&udp_bind_addr, sizeof(udp_bind_addr)) < 0) {
        perror("UDP bind failed");
        exit(EXIT_FAILURE);
    }

    tcp_listener = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_listener < 0) {
        perror("TCP socket creation failed");
        exit(EXIT_FAILURE);
    }

    int opt_val = 1;
    if (setsockopt(tcp_listener, SOL_SOCKET, SO_REUSEADDR, &opt_val, sizeof(int)) < 0) {
        perror("Setsockopt failed");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in tcp_bind_addr;
    memset(&tcp_bind_addr, 0, sizeof(tcp_bind_addr));
    tcp_bind_addr.sin_family = AF_INET;
    tcp_bind_addr.sin_addr.s_addr = inet_addr(LOCALHOST);
    tcp_bind_addr.sin_port = htons(MY_TCP_PORT);

    if (bind(tcp_listener, (struct sockaddr *)&tcp_bind_addr, sizeof(tcp_bind_addr)) < 0) {
        perror("TCP bind failed");
        exit(EXIT_FAILURE);
    }

    if (listen(tcp_listener, 10) < 0) {
        perror("Listen failed");
        exit(EXIT_FAILURE);
    }

    cout << "[Server M] Booting up using UDP on port " << MY_UDP_PORT << "." << endl;

    struct sigaction sa;
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    if (sigaction(SIGCHLD, &sa, NULL) < 0) {
        perror("Sigaction failed");
        exit(EXIT_FAILURE);
    }

    while(true) {
        struct sockaddr_in client_conn_addr;
        socklen_t sin_size = sizeof(client_conn_addr);
        int child_fd = accept(tcp_listener, (struct sockaddr *)&client_conn_addr, &sin_size);
        if (child_fd < 0) {
            continue;
        }

        if (!fork()) { 
            close(tcp_listener); 
            process_client_request(child_fd);
            exit(0);
        }
        close(child_fd); 
    }

    return 0;
}