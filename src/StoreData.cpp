#include "StoreData.h"

#include <DateFormat.h>
#include <StringForSize.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

BString
format_size(int64 bytes)
{
	char buffer[64];
	return BString(BPrivate::string_for_size(bytes, buffer, sizeof(buffer)));
}


BString
format_date(const char* isoDate)
{
	struct tm date = {};
	if (sscanf(isoDate, "%d-%d-%d", &date.tm_year, &date.tm_mon,
			&date.tm_mday) != 3) {
		return BString(isoDate);
	}
	date.tm_year -= 1900;
	date.tm_mon -= 1;
	date.tm_hour = 12;
	BString result;
	if (BDateFormat().Format(result, mktime(&date), B_LONG_DATE_FORMAT)
			!= B_OK) {
		return BString(isoDate);
	}
	return result;
}

StoreModel& the_store()
{
	static StoreModel store;
	return store;
}

const AppStatus& StoreModel::Status(const char* id) const
{
	static const AppStatus unknown;
	auto it = fStatus.find(id);
	return it == fStatus.end() ? unknown : it->second;
}

bool StoreModel::IsBusy(const char* id) const
{
	auto job = Status(id).job;
	return !fScanned || Checking() || (fJob && fJob->operation == Operation::Remove)
		|| (job != kNoJob && job != kFailed);
}

bool StoreModel::CanRemove(const char* id) const
{
	return !Active() && fScanned && Status(id).state != kAvailable;
}

int32 StoreModel::CountUpdates() const
{
	int32 count = 0;
	for (const auto& entry : fStatus)
		if (entry.second.state == kUpdatable) count++;
	return count;
}

bool StoreModel::Queue(const char* id, bool update)
{
	if (!find_app(id) || IsBusy(id) || Status(id).state != (update ? kUpdatable : kAvailable))
		return false;
	AppStatus& status = fStatus[id];
	status.job = kWaiting;
	status.jobIsUpdate = update;
	status.percent = 0;
	fQueue.emplace_back(id);
	return true;
}

bool StoreModel::Start(Operation operation, BHandler* target, const char* id)
{
	if (Active()) return false;
	int index = id ? FindApp(kCatalog, id) : -1;
	if (operation != Operation::Refresh && (index < 0 || !fScanned || kCatalog[index].hidden))
		return false;
	auto job = std::make_unique<PackageJob>(operation, index, target);
	if (!job->Start()) return false;
	fJob = std::move(job);
	if (index >= 0)
		fStatus[id].job = operation == Operation::Remove ? kRemoving : kDownloading;
	return true;
}

bool StoreModel::StartNext(BHandler* target)
{
	while (!Active() && !fQueue.empty()) {
		BString id = fQueue.front();
		fQueue.pop_front();
		// A previous job can have installed this app as a dependency.
		if (Status(id).job != kWaiting) continue;
		if (!Start(Operation::Install, target, id)) {
			fStatus[id].job = kNoJob;
			CancelAll();
			return false;
		}
	}
	return true;
}

void StoreModel::Progress(int32 percent)
{
	if (!fJob || fJob->operation != Operation::Install) return;
	AppStatus& status = fStatus[kCatalog[fJob->app].id];
	status.job = percent < 0 ? kInstalling : kDownloading;
	status.percent = percent < 0 ? 100 : percent;
}

bool StoreModel::Stop(const char* id)
{
	if (!find_app(id)) return false;
	AppStatus& status = fStatus[id];
	if (status.job == kWaiting) {
		fQueue.erase(std::remove(fQueue.begin(), fQueue.end(), id), fQueue.end());
		status.job = kNoJob;
		return true;
	}
	if (status.job != kDownloading || !fJob || status.canceling) return false;
	status.canceling = true;
	fJob->cancel = true;
	return true;
}

void StoreModel::CancelAll()
{
	for (const BString& id : fQueue) fStatus[id].job = kNoJob;
	fQueue.clear();
	if (fJob) fJob->cancel = true;
}

std::unique_ptr<PackageJob> StoreModel::Finish()
{
	auto job = std::move(fJob);
	job->Join();
	if (job->refreshed) kCatalog.swap(job->catalog);
	fScanned = job->scanned;
	if (!fScanned) fQueue.clear();
	std::map<BString, AppStatus> next;
	for (int i = 0; fScanned && i < AppCount(); i++) {
		const auto& app = kCatalog[i];
		if (app.hidden) continue;
		const auto& installed = job->installed[i];
		AppStatus& status = next[app.id];
		status.installedVersion = installed.version;
		status.launchPath = installed.launchPath;
		if (!installed.version.IsEmpty())
			status.state = installed.OlderThan(app) ? kUpdatable : kInstalled;
		const AppStatus& previous = Status(app.id);
		status.jobIsUpdate = status.state == kUpdatable;
		if (previous.job == kWaiting && status.state != kInstalled)
			status.job = kWaiting;
		if (job->operation == Operation::Install && job->failed && job->app == i
			&& status.state != kInstalled)
			status.job = kFailed;
	}
	fStatus.swap(next);
	return job;
}
