#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unordered_map>
#include <algorithm>
#include <iomanip>

using namespace std;

#define HOST_ADDR "127.0.0.1"
#define PORT_OFFSET 100
#define SERVICE_PORT (23000 + PORT_OFFSET)
#define BUF_LIMIT 4096


unordered_map<string, vector<int>> records_upc;
unordered_map<string, vector<int>> records_hsc;


bool is_peak(int slot) {
    return (slot == 5 || slot == 9);
}


double compute_single_lot_bill(const string& user, bool is_upc_lot) {
    double bill = 0.0;
    double rate_initial, rate_discounted;
    
    vector<int> user_slots;
    if (is_upc_lot) {
        if (records_upc.find(user) != records_upc.end()) {
            user_slots = records_upc[user];
        }
        rate_initial = 10.0;
        rate_discounted = 7.0;
    } else {
        if (records_hsc.find(user) != records_hsc.end()) {
            user_slots = records_hsc[user];
        }
        rate_initial = 15.0;
        rate_discounted = 10.0;
    }

    if (user_slots.empty()) return 0.0;


    sort(user_slots.begin(), user_slots.end());

    for (size_t i = 0; i < user_slots.size(); ++i) {
        int t_slot = user_slots[i];
        double current_rate;


        if (i == 0) {
            current_rate = rate_initial;
        } else {
            current_rate = rate_discounted;
        }

        if (is_peak(t_slot)) {
            current_rate *= 1.5;
        }

        bill += current_rate * 2.0;
    }

    return bill;
}

int main() {
    int net_socket = socket(AF_INET, SOCK_DGRAM, 0);
    if (net_socket < 0) {
        perror("Socket init failed");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in server_cfg;
    memset(&server_cfg, 0, sizeof(server_cfg));
    server_cfg.sin_family = AF_INET;
    server_cfg.sin_addr.s_addr = inet_addr(HOST_ADDR);
    server_cfg.sin_port = htons(SERVICE_PORT);

    if (bind(net_socket, (struct sockaddr *)&server_cfg, sizeof(server_cfg)) < 0) {
        perror("Bind failed");
        exit(EXIT_FAILURE);
    }

    cout << "Server P is up and running using UDP on port " << SERVICE_PORT << "." << endl;

    char incoming_data[BUF_LIMIT];
    struct sockaddr_in client_info;
    socklen_t client_len = sizeof(client_info);

    while (true) {
        memset(incoming_data, 0, BUF_LIMIT);
        int recv_len = recvfrom(net_socket, incoming_data, BUF_LIMIT - 1, 0, (struct sockaddr *)&client_info, &client_len);
        if (recv_len < 0) continue;

        incoming_data[recv_len] = '\0';
        stringstream ss(incoming_data);
        string type;
        ss >> type;

        string reply_msg = "";

        if (type == "CALC") {
            cout << "Server P received a pricing request from the main server." << endl;

            string u_name, spot;
            ss >> u_name >> spot;
            
            bool is_upc = (spot[0] == 'U');
            int slot_val;
            
            while (ss >> slot_val) {
                if (is_upc) {
                    records_upc[u_name].push_back(slot_val);
                } else {
                    records_hsc[u_name].push_back(slot_val);
                }
            }

            double cost_upc = compute_single_lot_bill(u_name, true);
            double cost_hsc = compute_single_lot_bill(u_name, false);
            double grand_total = cost_upc + cost_hsc;
            
            stringstream price_ss;
            price_ss << fixed << setprecision(2) << grand_total;
            string final_price = price_ss.str();

            reply_msg = "PRICE " + final_price;

            cout << "Calculated total price of $" << final_price << " for " << u_name << "." << endl;
            cout << "Server P finished sending the price to the main server." << endl;
        }
        else if (type == "REFUND") {
            cout << "Server P received a refund request from the main server." << endl;

            string u_name, spot;
            ss >> u_name >> spot;
            
            bool is_upc = (spot[0] == 'U');
            double refund_unit = is_upc ? 7.0 : 10.0;
            double refund_total = 0.0;
            int slot_val;

            while (ss >> slot_val) {
                vector<int>* target_vec = is_upc ? &records_upc[u_name] : &records_hsc[u_name];
                auto it = find(target_vec->begin(), target_vec->end(), slot_val);
                if (it != target_vec->end()) {
                    target_vec->erase(it);
                    refund_total += refund_unit * 2.0;
                }
            }

            stringstream refund_ss;
            refund_ss << fixed << setprecision(2) << refund_total;
            string final_refund = refund_ss.str();

            reply_msg = "REFUND " + final_refund;

            cout << "Calculated refund of $" << final_refund << " for " << u_name << "." << endl;
            cout << "Server P finished sending the refund amount to the main server." << endl;
        }

        if (sendto(net_socket, reply_msg.c_str(), reply_msg.length(), 0, (struct sockaddr *)&client_info, client_len) < 0) {
            perror("Sendto failed");
        }
    }

    close(net_socket);
    return 0;
}