#include "Packages.h"

#include <Alert.h>
#include <Directory.h>
#include <FindDirectory.h>
#include <Node.h>
#include <Path.h>
#include <curl/curl.h>
#include <openssl/evp.h>
#include <package/PackageInfoSet.h>
#include <package/PackageRoster.h>
#include <package/manager/Exceptions.h>
#include <package/manager/PackageManager.h>
#include <package/solver/SolverPackage.h>
#include <package/solver/SolverProblem.h>
#include <cstdio>
#include <ctime>
#include <string>
#include <unistd.h>

using namespace BPackageKit;
using namespace BPackageKit::BManager::BPrivate;

namespace {
const char* const kFeed = "https://raw.githubusercontent.com/airos-works/airStore/main/catalog.json";

struct Download {
	PackageJob& job;
	int64 limit;
	FILE* file = nullptr;
	std::string json;
	BString label;
	int64 written = 0;
	int percent = -1;
	std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> hash{EVP_MD_CTX_new(), EVP_MD_CTX_free};

	Download(PackageJob& job, int64 limit) : job(job), limit(limit) {}

	static size_t Write(char* data, size_t size, size_t count, void* context)
	{
		auto& d = *static_cast<Download*>(context);
		size_t length = size * count;
		if (d.job.cancel || length > size_t(d.limit - d.written)) return 0;
		if (d.file) {
			if (fwrite(data, 1, length, d.file) != length
				|| EVP_DigestUpdate(d.hash.get(), data, length) != 1) return 0;
		} else {
			try { d.json.append(data, length); }
			catch (...) { return 0; }
		}
		d.written += length;
		int percent = int(d.written * 100 / d.limit);
		if (d.file && percent != d.percent) {
			d.percent = percent;
			d.job.Progress(d.label, percent);
		}
		return length;
	}

	static int Cancel(void* context, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
	{
		return static_cast<Download*>(context)->job.cancel ? 1 : 0;
	}

	void Get(const char* url)
	{
		std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
		if (!curl) throw BString("Could not start the download.");
		CURL* handle = curl.get();
		char detail[CURL_ERROR_SIZE] = {};
		curl_easy_setopt(handle, CURLOPT_ERRORBUFFER, detail);
		curl_easy_setopt(handle, CURLOPT_URL, url);
		curl_easy_setopt(handle, CURLOPT_USERAGENT, "airStore/0.1");
		curl_easy_setopt(handle, CURLOPT_CAINFO, "/boot/system/data/ssl/CARootCertificates.pem");
		curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 1L);
		curl_easy_setopt(handle, CURLOPT_MAXREDIRS, 5L);
		curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "https");
		curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS_STR, "https");
		curl_easy_setopt(handle, CURLOPT_FAILONERROR, 1L);
		curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
		curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT, 12L);
		curl_easy_setopt(handle, CURLOPT_TIMEOUT, file ? 3600L : 20L);
		curl_easy_setopt(handle, CURLOPT_LOW_SPEED_LIMIT, 100L);
		curl_easy_setopt(handle, CURLOPT_LOW_SPEED_TIME, 30L);
		curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, Write);
		curl_easy_setopt(handle, CURLOPT_WRITEDATA, this);
		curl_easy_setopt(handle, CURLOPT_NOPROGRESS, 0L);
		curl_easy_setopt(handle, CURLOPT_XFERINFOFUNCTION, Cancel);
		curl_easy_setopt(handle, CURLOPT_XFERINFODATA, this);
		CURLcode result = curl_easy_perform(handle);
		long status = 0;
		curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
		if (job.cancel) throw BString("Download canceled.");
		if (result != CURLE_OK || status != 200) {
			if (result == CURLE_PEER_FAILED_VERIFICATION && time(nullptr) < 1767225600)
				throw BString("Check the system date and time, then refresh the catalog.");
			BString error("Download failed · ");
			error << (detail[0] ? detail : curl_easy_strerror(result));
			if (status) error << " (HTTP " << int32(status) << ")";
			throw error;
		}
	}

	void Package(const Listing& item, const char* path)
	{
		label << "Downloading " << item.name << "  ·  " << item.size;
		job.Progress(label, 0);
		if (!hash || EVP_DigestInit_ex(hash.get(), EVP_sha256(), nullptr) != 1)
			throw BString("Could not start package verification.");
		std::unique_ptr<FILE, decltype(&fclose)> output(fopen(path, "wb"), fclose);
		if (!output) throw BString("Could not create a temporary package.");
		file = output.get();
		Get(item.AssetURL());
		if (fclose(output.release()) || written != item.bytes)
			throw BString("Incomplete package. Check free space and try again.");
		unsigned char digest[EVP_MAX_MD_SIZE];
		unsigned int length;
		if (EVP_DigestFinal_ex(hash.get(), digest, &length) != 1 || length != 32)
			throw BString("Could not verify the package.");
		char hex[65];
		for (unsigned i = 0; i < length; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
		if (item.digest != hex) throw BString("Package checksum mismatch. Nothing was installed.");
		BPackageInfo info;
		if (info.ReadFromPackageFile(path) != B_OK || info.Name() != item.id
			|| info.Version().ToString() != item.version || item.architecture != info.ArchitectureName())
			throw BString("Package identity does not match the catalog.");
	}
};

struct Staging {
	BString directory;
	std::vector<BString> paths;
	Staging()
	{
		BPath tmp;
		if (find_directory(B_SYSTEM_TEMP_DIRECTORY, &tmp) != B_OK)
			throw BString("Temporary directory unavailable.");
		BString pattern(tmp.Path());
		pattern << "/airStore-XXXXXX";
		char* path = pattern.LockBuffer(pattern.Length());
		bool created = mkdtemp(path) != nullptr;
		pattern.UnlockBuffer();
		if (!created) throw BString("Cannot make a download directory.");
		directory = pattern;
	}
	~Staging()
	{
		for (const auto& path : paths) unlink(path);
		rmdir(directory);
	}
};

// Use the same solver and transactions as pkgman. Refuse collateral removals
// and require confirmation for any extra packages from configured repositories.
class Manager : public BPackageManager, public BPackageManager::UserInteractionHandler {
public:
	Manager(bool home, const Catalog& planned, const BString& remove)
		: BPackageManager(home ? B_PACKAGE_INSTALLATION_LOCATION_HOME
			: B_PACKAGE_INSTALLATION_LOCATION_SYSTEM, &fClient, this),
		  fPlanned(planned), fRemove(remove), fTarget(fLocation) {}

	void HandleProblems() override
	{
		BString problem("Cannot apply this change. ");
		if (Solver()->CountProblems()) problem << Solver()->ProblemAt(0)->ToString();
		throw problem;
	}

	void ConfirmChanges(bool) override
	{
		BString extra, licenses, runtimes;
		for (int r = 0; auto* repo = fInstalledRepositories.ItemAt(r); r++) {
			auto& removed = repo->PackagesToDeactivate();
			for (int i = 0; auto* p = removed.ItemAt(i); i++) {
				int index = FindApp(fPlanned, p->Name());
				if ((fRemove == p->Name() || (index >= 0
						&& p->Version() < BPackageVersion(fPlanned[index].version)))
					&& repo->Location() == fTarget) continue;
				BString error("This would also remove or replace ");
				error << p->VersionedName() << ". No changes were made.";
				throw error;
			}
			auto& added = repo->PackagesToActivate();
			for (int i = 0; auto* p = added.ItemAt(i); i++) {
				int index = FindApp(fPlanned, p->Name());
				if (index < 0) extra << "\n" << p->VersionedName();
				else if (p->Repository() != fLocalRepository
					|| p->Version().ToString() != fPlanned[index].version)
					throw BString("The solver selected an unexpected package.");
				if (index >= 0 && fPlanned[index].hidden) {
					if (!runtimes.IsEmpty()) runtimes << ", ";
					runtimes << p->Name();
				}
				if (p->Info().Flags() & B_PACKAGE_FLAG_APPROVE_LICENSE)
					licenses << "\n" << p->Name() << " · " << p->Info().LicenseList().Join(", ");
			}
		}
		if (!runtimes.IsEmpty() || !extra.IsEmpty() || !licenses.IsEmpty() || !fRemove.IsEmpty()) {
			BString question;
			if (!fRemove.IsEmpty()) question << "Remove " << fRemove << "?";
			if (!runtimes.IsEmpty()) question << "Install or update these dependencies?\n" << runtimes;
			if (!extra.IsEmpty()) question << "\nInstall dependencies from configured repositories?" << extra;
			if (!licenses.IsEmpty()) question << "\nAccept the following licenses?" << licenses;
			auto* alert = new BAlert("Confirm changes", question, "Cancel",
				fRemove.IsEmpty() ? "Install" : "Remove", nullptr, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
			alert->SetDefaultButton(alert->ButtonAt(0));
			alert->SetShortcut(0, B_ESCAPE);
			if (alert->Go() != 1) throw BAbortedByUserException();
		}
	}
private:
	ClientInstallationInterface fClient;
	const Catalog& fPlanned;
	BString fRemove;
	BPackageInstallationLocation fTarget;
};

void Plan(const PackageJob& job, int app, bool home, Catalog& plan)
{
	const auto& item = job.catalog[app];
	if (FindApp(plan, item.id) >= 0) return;
	const auto& state = job.installed[app];
	if (!state.version.IsEmpty() && (home || !state.home) && !state.OlderThan(item)) return;
	for (const auto& dep : item.dependencies) Plan(job, FindApp(job.catalog, dep), home, plan);
	plan.push_back(item);
}
}

bool InstalledApp::OlderThan(const Listing& item) const
{
	return !version.IsEmpty() && BPackageVersion(version) < BPackageVersion(item.version);
}

PackageJob::PackageJob(Operation op, int index, BHandler* handler)
	: operation(op), app(index), catalog(kCatalog), target(handler) {}

bool PackageJob::Start()
{
	thread = spawn_thread(Run, "airStore packages", B_NORMAL_PRIORITY, this);
	return thread >= B_OK && resume_thread(thread) == B_OK;
}

void PackageJob::Join()
{
	status_t result;
	if (thread >= B_OK) wait_for_thread(thread, &result);
	thread = -1;
}

void PackageJob::Progress(const BString& text, int percent)
{
	BMessage message(kProgress);
	message.AddString("text", text);
	message.AddInt32("percent", percent);
	target.SendMessage(&message);
}

int32 PackageJob::Run(void* arg)
{
	auto& job = *static_cast<PackageJob*>(arg);
	try {
		job.Execute();
	} catch (const BString& error) {
		job.notice = error;
		job.failed = !job.cancel;
	} catch (const BAbortedByUserException&) {
		job.notice = "Canceled.";
	} catch (const BException& error) {
		job.notice = error.Message();
		job.failed = true;
	} catch (...) {
		job.notice = "Package operation failed.";
		job.failed = true;
	}
	job.target.SendMessage(kDone);
	return B_OK;
}

// Resolve the installed package's own Deskbar entry, including launchers.
// Neither a command nor an executable path comes from the network catalog.
static void FindLaunchers(BDirectory& menu, const Catalog& catalog,
	std::vector<InstalledApp>& state, bool home, int depth = 0)
{
	BEntry entry;
	while (menu.GetNextEntry(&entry, false) == B_OK) {
		if (entry.IsDirectory() && depth < 4) {
			BDirectory subdir(&entry);
			FindLaunchers(subdir, catalog, state, home, depth + 1);
			continue;
		}
		BPath path(&entry);
		if (path.InitCheck() != B_OK) continue;
		// Read the link itself. Its executable can belong to a shared
		// runtime (for example, pgAdmin's launcher uses Aurora).
		BNode node(&entry);
		BString owner;
		if (node.ReadAttrString("SYS:PACKAGE", &owner) != B_OK) continue;
		int32 separator = owner.FindFirst('-');
		if (separator < 0) continue;
		int index = FindApp(catalog, owner.Truncate(separator));
		if (index >= 0 && !state[index].version.IsEmpty() && state[index].home == home
			&& state[index].launchPath.IsEmpty())
			state[index].launchPath = path.Path();
	}
}

void PackageJob::Scan()
{
	std::vector<InstalledApp> state(catalog.size());
	BPackageRoster roster;
	for (auto location : {B_PACKAGE_INSTALLATION_LOCATION_SYSTEM, B_PACKAGE_INSTALLATION_LOCATION_HOME}) {
		BPackageInfoSet packages;
		status_t result = roster.GetActivePackages(location, packages);
		if (result != B_OK) {
			if (location == B_PACKAGE_INSTALLATION_LOCATION_HOME && result == B_ENTRY_NOT_FOUND) continue;
			throw BString("Could not read installed packages.");
		}
		auto it = packages.GetIterator();
		while (auto* info = it.Next()) {
			int index = FindApp(catalog, info->Name());
			if (index >= 0) state[index] = {info->Version().ToString(),
				location == B_PACKAGE_INSTALLATION_LOCATION_HOME, {}};
		}
	}
	for (bool home : {true, false}) {
		BPath path;
		if (find_directory(home ? B_USER_DATA_DIRECTORY : B_SYSTEM_DATA_DIRECTORY, &path) != B_OK)
			continue;
		path.Append("deskbar/menu");
		BDirectory menu(path.Path());
		if (menu.InitCheck() == B_OK) FindLaunchers(menu, catalog, state, home);
	}
	installed.swap(state);
	scanned = true;
}

void PackageJob::Execute()
{
	if (operation == Operation::Refresh) {
		try {
			Download feed(*this, kCatalogLimit);
			feed.Get(kFeed);
			if (!ParseCatalog(feed.json.data(), feed.json.size(), catalog))
				throw BString("Invalid catalog.");
			refreshed = true;
			notice = "Catalog up to date";
		} catch (const BString& error) {
			notice = "Using offline catalog · ";
			notice << error;
		}
		Scan();
		return;
	}
	Scan();
	Change();
}

void PackageJob::Change()
{
	const Listing& item = catalog[app];
	bool home = installed[app].home;
	bool updating = !installed[app].version.IsEmpty();
	Catalog plan;
	if (operation == Operation::Remove) {
		if (installed[app].version.IsEmpty()) throw BString("Package is already absent.");
		Manager manager(home, plan, item.id);
		const char* name = item.id.String();
		manager.Uninstall(&name, 1);
	} else {
		Plan(*this, app, home, plan);
		if (plan.empty()) throw BString("Already installed.");
		Staging stage;
		for (const auto& entry : plan) {
			if (cancel) throw BString("Download canceled.");
			BString path(stage.directory);
			path << "/" << entry.id << "-" << entry.version << "-" << entry.architecture << ".hpkg";
			stage.paths.push_back(path);
			Download(*this, entry.bytes).Package(entry, path);
		}
		std::vector<const char*> paths;
		for (const auto& path : stage.paths) paths.push_back(path.String());
		Progress("Resolving dependencies and installing…", -1);
		if (cancel) throw BString("Download canceled.");
		Manager manager(home, plan, "");
		manager.Install(paths.data(), paths.size(), false);
	}
	scanned = false;
	Scan();
	const auto& current = installed[app];
	if (operation == Operation::Remove ? (!current.version.IsEmpty() && current.home == home)
			: current.version != item.version)
		throw BString("Package state changed. Refresh to check the installed version.");
	notice = item.name;
	notice << (operation == Operation::Remove ? " removed" : updating ? " updated" : " installed");
	if (BPackageRoster().IsRebootNeeded()) notice << " · Restart to finish";
}
