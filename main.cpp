#include "webview.h"

#include <curl/curl.h>

#include <chrono>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <mach-o/dyld.h>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <iostream>

namespace {

constexpr const char *kClickHouseUrl = "https://sql-clickhouse.clickhouse.com/?user=demo";
constexpr const char *kDownloadsTable =
    "pypi.pypi_downloads_per_day_by_version_by_python_by_country";

struct QueryOptions {
  std::string package;
  std::string start_date;
  std::string end_date;
  int limit{100};
  bool full_history{false};
};

size_t write_callback(char *ptr, size_t size, size_t nmemb, void *userdata) {
  auto *out = static_cast<std::string *>(userdata);
  out->append(ptr, size * nmemb);
  return size * nmemb;
}

std::string json_escape(const std::string &value) {
  std::ostringstream out;
  for (char c : value) {
    switch (c) {
    case '\\':
      out << "\\\\";
      break;
    case '"':
      out << "\\\"";
      break;
    case '\b':
      out << "\\b";
      break;
    case '\f':
      out << "\\f";
      break;
    case '\n':
      out << "\\n";
      break;
    case '\r':
      out << "\\r";
      break;
    case '\t':
      out << "\\t";
      break;
    default:
      if (static_cast<unsigned char>(c) < 0x20) {
        out << "\\u" << std::hex << std::setw(4) << std::setfill('0')
            << static_cast<int>(static_cast<unsigned char>(c));
      } else {
        out << c;
      }
    }
  }
  return out.str();
}

std::string json_string(const std::string &value) {
  return "\"" + json_escape(value) + "\"";
}

std::string ok_json(const std::string &data_json) {
  return "{\"ok\":true,\"data\":" + data_json + "}";
}

std::string error_json(const std::string &message, const std::string &hint = "") {
  return "{\"ok\":false,\"error\":" + json_string(message) +
         ",\"hint\":" + json_string(hint) + "}";
}

std::string sql_string(const std::string &value) {
  std::string out = "'";
  for (char c : value) {
    if (c == '\\') {
      out += "\\\\";
    } else if (c == '\'') {
      out += "\\'";
    } else {
      out += c;
    }
  }
  out += "'";
  return out;
}

std::string today_minus_days(int days) {
  auto now = std::chrono::system_clock::now() - std::chrono::hours(24 * days);
  std::time_t t = std::chrono::system_clock::to_time_t(now);
  std::tm local{};
  localtime_r(&t, &local);
  std::ostringstream out;
  out << std::put_time(&local, "%Y-%m-%d");
  return out.str();
}

std::string post_clickhouse(const std::string &sql) {
  CURL *curl = curl_easy_init();
  if (!curl) {
    throw std::runtime_error("Could not initialize libcurl.");
  }

  std::string body;
  std::string error(CURL_ERROR_SIZE, '\0');
  struct curl_slist *headers = nullptr;
  headers = curl_slist_append(headers, "Content-Type: text/plain; charset=utf-8");

  curl_easy_setopt(curl, CURLOPT_URL, kClickHouseUrl);
  curl_easy_setopt(curl, CURLOPT_POST, 1L);
  curl_easy_setopt(curl, CURLOPT_POSTFIELDS, sql.c_str());
  curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(sql.size()));
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
  curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error.data());
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 120L);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

  CURLcode result = curl_easy_perform(curl);
  long status = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);

  if (result != CURLE_OK) {
    throw std::runtime_error("Could not connect to ClickPy ClickHouse: " +
                             std::string(error.c_str()));
  }
  if (status < 200 || status >= 300) {
    throw std::runtime_error("ClickHouse rejected the query: " + body);
  }
  return body;
}

std::string jsoneachrow_to_array(const std::string &rows) {
  std::string out = "[";
  bool first = true;
  std::istringstream stream(rows);
  std::string line;
  while (std::getline(stream, line)) {
    if (line.empty()) {
      continue;
    }
    if (!first) {
      out += ",";
    }
    out += line;
    first = false;
  }
  out += "]";
  return out;
}

std::string extract_download_total(const std::string &rows) {
  static const std::regex pattern("\"downloads\"\\s*:\\s*\"?([0-9]+)\"?");
  std::smatch match;
  if (std::regex_search(rows, match, pattern)) {
    return match[1].str();
  }
  return "0";
}

std::string json_arg(const std::string &args, int index) {
  return webview::detail::json_parse(args, "", index);
}

std::string js_args_1(const std::string &value) {
  return "[" + json_string(value) + "]";
}

std::string js_args_2(const std::string &a, const std::string &b) {
  return "[" + json_string(a) + "," + json_string(b) + "]";
}

std::string object_value(const std::string &object, const std::string &key) {
  return webview::detail::json_parse(object, key, 0);
}

bool truthy(const std::string &value) {
  return value == "true" || value == "1";
}

int clamp_limit(const std::string &value) {
  int limit = 100;
  try {
    if (!value.empty()) {
      limit = std::stoi(value);
    }
  } catch (...) {
    limit = 100;
  }
  if (limit < 10) {
    return 10;
  }
  if (limit > 1000) {
    return 1000;
  }
  return limit;
}

QueryOptions parse_options(const std::string &args) {
  std::string payload = json_arg(args, 0);
  QueryOptions options;
  options.package = object_value(payload, "package");
  options.start_date = object_value(payload, "startDate");
  options.end_date = object_value(payload, "endDate");
  options.full_history = truthy(object_value(payload, "fullHistory"));
  options.limit = clamp_limit(object_value(payload, "limit"));

  static const std::regex package_re("^[A-Za-z0-9][A-Za-z0-9._-]*$");
  if (!std::regex_match(options.package, package_re)) {
    throw std::runtime_error("Enter a valid PyPI package name.");
  }
  for (char &c : options.package) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  if (!options.full_history && (options.start_date.empty() || options.end_date.empty())) {
    throw std::runtime_error("Choose a start and end date, or enable full history.");
  }
  return options;
}

std::string where_clause(const QueryOptions &options) {
  std::string where = "d.project = " + sql_string(options.package);
  if (!options.full_history) {
    where += " AND d.date BETWEEN toDate(" + sql_string(options.start_date) +
             ") AND toDate(" + sql_string(options.end_date) + ")";
  }
  return where;
}

std::string analyze_package(const std::string &args) {
  try {
    QueryOptions options = parse_options(args);
    const std::string where = where_clause(options);
    const int limit = options.limit;

    const std::string total_sql =
        "SELECT sum(d.count) AS downloads FROM " + std::string(kDownloadsTable) +
        " AS d WHERE " + where + " FORMAT JSONEachRow";
    const std::string countries_sql =
        "SELECT ifNull(nullIf(c.name, ''), if(d.country_code = '', 'Unknown', d.country_code)) AS name, "
        "sum(d.count) AS downloads FROM " +
        std::string(kDownloadsTable) +
        " AS d LEFT JOIN pypi.countries AS c ON d.country_code = c.code WHERE " +
        where + " GROUP BY name ORDER BY downloads DESC LIMIT " +
        std::to_string(limit) + " FORMAT JSONEachRow";
    const std::string versions_sql =
        "SELECT if(d.version = '', 'Unknown', d.version) AS name, sum(d.count) AS downloads "
        "FROM " +
        std::string(kDownloadsTable) + " AS d WHERE " + where +
        " GROUP BY name ORDER BY downloads DESC LIMIT " + std::to_string(limit) +
        " FORMAT JSONEachRow";
    const std::string python_sql =
        "SELECT if(d.python_minor = '', 'Unknown', d.python_minor) AS name, sum(d.count) AS downloads "
        "FROM " +
        std::string(kDownloadsTable) + " AS d WHERE " + where +
        " GROUP BY name ORDER BY downloads DESC LIMIT " + std::to_string(limit) +
        " FORMAT JSONEachRow";
    const std::string matrix_sql =
        "SELECT ifNull(nullIf(c.name, ''), if(d.country_code = '', 'Unknown', d.country_code)) AS country, "
        "if(d.version = '', 'Unknown', d.version) AS packageVersion, "
        "if(d.python_minor = '', 'Unknown', d.python_minor) AS pythonVersion, "
        "sum(d.count) AS downloads FROM " +
        std::string(kDownloadsTable) +
        " AS d LEFT JOIN pypi.countries AS c ON d.country_code = c.code WHERE " +
        where +
        " GROUP BY country, packageVersion, pythonVersion ORDER BY downloads DESC LIMIT " +
        std::to_string(limit) + " FORMAT JSONEachRow";
    const std::string daily_sql =
        "SELECT toString(d.date) AS date, sum(d.count) AS downloads FROM " +
        std::string(kDownloadsTable) + " AS d WHERE " + where +
        " GROUP BY d.date ORDER BY d.date ASC FORMAT JSONEachRow";

    std::string total_rows = post_clickhouse(total_sql);
    std::string data = "{";
    data += "\"package\":" + json_string(options.package) + ",";
    data += "\"startDate\":" + json_string(options.full_history ? "" : options.start_date) + ",";
    data += "\"endDate\":" + json_string(options.full_history ? "" : options.end_date) + ",";
    data += "\"fullHistory\":" + std::string(options.full_history ? "true" : "false") + ",";
    data += "\"totalDownloads\":" + extract_download_total(total_rows) + ",";
    data += "\"countries\":" + jsoneachrow_to_array(post_clickhouse(countries_sql)) + ",";
    data += "\"packageVersions\":" + jsoneachrow_to_array(post_clickhouse(versions_sql)) + ",";
    data += "\"pythonVersions\":" + jsoneachrow_to_array(post_clickhouse(python_sql)) + ",";
    data += "\"dailyDownloads\":" + jsoneachrow_to_array(post_clickhouse(daily_sql)) + ",";
    data += "\"matrix\":" + jsoneachrow_to_array(post_clickhouse(matrix_sql));
    data += "}";
    return ok_json(data);
  } catch (const std::exception &e) {
    return error_json(e.what(), "Try a shorter date range if the public demo service is busy.");
  }
}

std::string search_authors(const std::string &args) {
  try {
    const std::string query = json_arg(args, 0);
    const int limit = clamp_limit(json_arg(args, 1));
    if (query.size() < 2) {
      throw std::runtime_error("Type at least 2 characters to search authors.");
    }
    const std::string needle = sql_string(query);
    const std::string sql =
        "WITH author_projects AS ("
        "SELECT author, lower(name) AS project, max(upload_time) AS latestUpload "
        "FROM pypi.projects WHERE author != '' AND positionCaseInsensitive(author, " +
        needle +
        ") > 0 GROUP BY author, project) "
        "SELECT author AS name, count() AS projectCount, ifNull(sum(dl.count), 0) AS downloads, "
        "toString(max(latestUpload)) AS latestUpload "
        "FROM author_projects LEFT JOIN pypi.pypi_downloads AS dl ON author_projects.project = dl.project "
        "GROUP BY author ORDER BY downloads DESC, projectCount DESC LIMIT " +
        std::to_string(limit) + " FORMAT JSONEachRow";
    return ok_json("{\"authors\":" + jsoneachrow_to_array(post_clickhouse(sql)) + "}");
  } catch (const std::exception &e) {
    return error_json(e.what());
  }
}

std::string author_details(const std::string &args) {
  try {
    const std::string author = json_arg(args, 0);
    const int limit = clamp_limit(json_arg(args, 1));
    if (author.empty()) {
      throw std::runtime_error("Select an author first.");
    }
    const std::string author_sql = sql_string(author);
    const std::string sql =
        "WITH latest AS ("
        "SELECT lower(name) AS projectKey, anyLast(name) AS projectName, "
        "argMax(summary, upload_time) AS summary, argMax(version, upload_time) AS latestVersion, "
        "argMax(requires_python, upload_time) AS requiresPython, argMax(home_page, upload_time) AS homePage, "
        "argMax(license, upload_time) AS license, argMax(author_email, upload_time) AS authorEmail, "
        "argMax(maintainer, upload_time) AS maintainer, max(upload_time) AS latestUpload, "
        "uniqExact(version) AS versionCount, count() AS fileCount, sum(size) AS totalFileBytes "
        "FROM pypi.projects WHERE author = " +
        author_sql +
        " GROUP BY projectKey) "
        "SELECT projectName AS name, summary, latestVersion, requiresPython, homePage, license, authorEmail, maintainer, "
        "toString(latestUpload) AS latestUpload, versionCount, fileCount, totalFileBytes, "
        "ifNull(dl.count, 0) AS downloads "
        "FROM latest LEFT JOIN pypi.pypi_downloads AS dl ON latest.projectKey = dl.project "
        "ORDER BY downloads DESC, latestUpload DESC LIMIT " +
        std::to_string(limit) + " FORMAT JSONEachRow";
    std::string data = "{\"author\":" + json_string(author) +
                       ",\"projects\":" + jsoneachrow_to_array(post_clickhouse(sql)) + "}";
    return ok_json(data);
  } catch (const std::exception &e) {
    return error_json(e.what());
  }
}

std::string defaults(const std::string &) {
  std::string data = "{";
  data += "\"startDate\":" + json_string(today_minus_days(30)) + ",";
  data += "\"endDate\":" + json_string(today_minus_days(0)) + ",";
  data += "\"source\":\"ClickPy public ClickHouse\",";
  data += "\"runtime\":\"C++ webview.h\"";
  data += "}";
  return ok_json(data);
}

std::string file_url(const std::string &path) {
  std::string out = "file://";
  for (char c : path) {
    if (c == ' ') {
      out += "%20";
    } else {
      out += c;
    }
  }
  return out;
}

std::filesystem::path executable_dir() {
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::string buffer(size, '\0');
  if (_NSGetExecutablePath(buffer.data(), &size) != 0) {
    return std::filesystem::current_path();
  }
  return std::filesystem::weakly_canonical(std::filesystem::path(buffer.c_str()))
      .parent_path();
}

std::filesystem::path web_index_path() {
  const auto exe_dir = executable_dir();
  const auto bundled = exe_dir.parent_path() / "Resources" / "web" / "index.html";
  if (std::filesystem::exists(bundled)) {
    return bundled;
  }
  return std::filesystem::current_path() / "web" / "index.html";
}

} // namespace

int main(int argc, char **argv) {
  curl_global_init(CURL_GLOBAL_DEFAULT);
  if (argc > 1 && std::string(argv[1]) == "--self-test") {
    std::string payload =
        "{\"package\":\"requests\",\"startDate\":\"2026-05-01\",\"endDate\":\"2026-05-06\",\"limit\":\"10\"}";
    std::cout << analyze_package(js_args_1(payload)).substr(0, 500) << "\n";
    std::cout << search_authors(js_args_2("NumPy", "10")).substr(0, 500) << "\n";
    std::cout << author_details(js_args_2("NumPy Developers", "10")).substr(0, 500) << "\n";
    curl_global_cleanup();
    return 0;
  }
  try {
    webview::webview app(true, nullptr);
    app.set_title("PyPI Download Tracker");
    app.set_size(1180, 800, WEBVIEW_HINT_NONE);
    app.set_size(920, 620, WEBVIEW_HINT_MIN);
    app.bind("nativeDefaults", defaults);
    app.bind("nativeAnalyze", analyze_package);
    app.bind("nativeSearchAuthors", search_authors);
    app.bind("nativeAuthorDetails", author_details);
    app.navigate(file_url(web_index_path().string()));
    app.run();
  } catch (const std::exception &e) {
    curl_global_cleanup();
    return 1;
  }
  curl_global_cleanup();
  return 0;
}
